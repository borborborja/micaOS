#include <jni.h>
#include <whisper.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {
// One local decoder, owned only while a recording is being transcribed.
// The UI cancels by ticket, never by passing a native pointer between threads.
std::mutex guard;
std::unique_ptr<whisper_context,decltype(&whisper_free)> model{nullptr,whisper_free};
std::atomic<jlong> active{0};
jlong owner;
bool stopped(void *data){return active.load()!=*static_cast<jlong *>(data);}
void quiet(ggml_log_level,const char *,void *){}
const char *code(int index){
  switch(index){
    case 0:return "ca";
    case 1:return "es";
    case 2:return "en";
    case 3:return "it";
    default:return nullptr;
  }
}
}

extern "C" JNIEXPORT jboolean JNICALL
Java_cat_micaos_pocket_WhisperNotes_load(JNIEnv *env,jclass,jlong ticket,jstring file){
  std::lock_guard<std::mutex> hold(guard);
  if(model || !ticket || !file)return false;
  whisper_log_set(quiet,nullptr);
  const char *path=env->GetStringUTFChars(file,nullptr);
  if(!path)return false;
  auto cfg=whisper_context_default_params();
  cfg.use_gpu=false;
  try{model.reset(whisper_init_from_file_with_params(path,cfg));}catch(...){model.reset();}
  env->ReleaseStringUTFChars(file,path);
  if(!model || !whisper_is_multilingual(model.get())){model.reset();return false;}
  owner=ticket;
  active=ticket;
  return true;
}

extern "C" JNIEXPORT void JNICALL
Java_cat_micaos_pocket_WhisperNotes_stop(JNIEnv *,jclass,jlong ticket){
  active.compare_exchange_strong(ticket,0);
}

extern "C" JNIEXPORT void JNICALL
Java_cat_micaos_pocket_WhisperNotes_release(JNIEnv *,jclass,jlong ticket){
  std::lock_guard<std::mutex> hold(guard);
  if(ticket==owner){active=0;owner=0;model.reset();}
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_cat_micaos_pocket_WhisperNotes_decode(JNIEnv *env,jclass,jlong ticket,jbyteArray data,
                                         jint first,jint second,jint threads){
  std::lock_guard<std::mutex> hold(guard);
  if(!model || ticket!=owner || stopped(&ticket) || !data || !code(first) ||
     (second!=-1 && (!code(second) || first==second)))return nullptr;
  const int bytes=env->GetArrayLength(data);
  if(bytes<2 || bytes%2 || bytes>32000*15)return nullptr;
  try{
    const int count=bytes/2;
    std::vector<int16_t> pcm(count);
    env->GetByteArrayRegion(data,0,bytes,reinterpret_cast<jbyte *>(pcm.data()));
    if(env->ExceptionCheck())return nullptr;
    std::vector<float> samples(count);
    int peak=0;
    for(int i=0;i<count;++i){
      samples[i]=pcm[i]/32768.0f;
      peak=std::max(peak,std::abs(int(pcm[i])));
    }
    if(peak<32 || count<1600)return env->NewByteArray(0);
    auto *ctx=model.get();
    const int cpus=std::clamp(int(threads),1,4);
    const char *language=code(first);
    if(second>=0){
      // Constrain the final decoder to the requested pair for each chunk.
      // An unrelated winning language cannot replace the primary.
      std::vector<float> scores(whisper_lang_max_id()+1);
      if(whisper_pcm_to_mel(ctx,samples.data(),count,cpus)!=0 || stopped(&ticket))return nullptr;
      const int winner=whisper_lang_auto_detect(ctx,0,cpus,scores.data());
      if(winner<0 || stopped(&ticket))return nullptr;
      const int a=whisper_lang_id(language),b=whisper_lang_id(code(second));
      if(a<0 || b<0)return nullptr;
      // Short clips and close accents often have ambiguous scores. Prefer
      // the primary unless the second is a confident winner across all
      // languages. A bare majority can mislabel Catalan as Spanish.
      if(winner==b && scores[b]>=0.70f)language=code(second);
    }
    auto p=whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    p.n_threads=cpus;
    p.language=language;
    p.detect_language=false;
    p.translate=false;
    p.no_context=true;
    p.print_special=p.print_progress=p.print_realtime=p.print_timestamps=false;
    p.abort_callback=stopped;
    p.abort_callback_user_data=&ticket;
    p.temperature_inc=0;
    p.greedy.best_of=1;
    if(whisper_full(ctx,p,samples.data(),count)!=0 || stopped(&ticket))return nullptr;
    std::string text;
    for(int i=0;i<whisper_full_n_segments(ctx);i++){
      if(whisper_full_get_segment_no_speech_prob(ctx,i)>0.8f)continue;
      const char *part=whisper_full_get_segment_text(ctx,i);
      if(part)text+=part;
    }
    // Text is standard UTF-8. JNI strings accept only modified UTF-8.
    auto out=env->NewByteArray(text.size());
    if(out && !text.empty())env->SetByteArrayRegion(out,0,text.size(),reinterpret_cast<const jbyte *>(text.data()));
    return out;
  }catch(...){return nullptr;}
}
