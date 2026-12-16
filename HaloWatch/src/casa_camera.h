#pragma once
#include "casa_http.h"
#include <jpeg_decoder.h>
#include <strings.h>

// Use Home Assistant's authenticated proxy only. Never fetch a URL from
// entity attributes, put a token in a URL, or follow a redirect.
namespace Casa::Video {
struct Decoder {
  Framer frame;
  alignas(8) uint8_t scratch[6144];
  bool accepted=false,still=false;
  unsigned preparedAt=0,displayed=0;
  static bool mime(const char *v,const char *type) {
    const auto len=strlen(type);
    return !strncasecmp(v,type,len) && (!v[len] || v[len]==';' || v[len]==' ');
  }
  static esp_err_t event(esp_http_client_event_t *e) {
    if(e->event_id==HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
       !strcasecmp(e->header_key,"Content-Type")) {
      auto &d=*static_cast<Decoder *>(e->user_data);
      d.accepted=d.still ? mime(e->header_value,"image/jpeg") || mime(e->header_value,"image/jpg") :
          mime(e->header_value,"multipart/x-mixed-replace");
    }
    return ESP_OK;
  }
  bool decode(Feed &output) {
    // Drop excess frames rather than queuing live video behind a slow screen.
    if(!still && displayed && millis()-preparedAt<125)return true;
    auto *next=output.write();
    if(!next)return true;
    preparedAt=millis();
    esp_jpeg_image_cfg_t options{};
    options.indata=frame.jpeg;
    options.indata_size=frame.count;
    options.outbuf=reinterpret_cast<uint8_t *>(next->pixels);
    options.outbuf_size=sizeof(next->pixels);
    options.out_format=JPEG_IMAGE_FORMAT_RGB565;
    options.out_scale=static_cast<esp_jpeg_image_scale_t>(frame.shift);
    options.flags.swap_color_bytes=1;
    options.advanced.working_buffer=scratch;
    options.advanced.working_buffer_size=sizeof(scratch);
    esp_jpeg_image_output_t result{};
    if(esp_jpeg_decode(&options,&result)!=ESP_OK ||
       !result.width || !result.height || result.width>480 || result.height>480 ||
       result.output_len>sizeof(next->pixels) || result.output_len!=unsigned(result.width)*result.height*2u)return false;
    output.submit(result.width,result.height,still);
    displayed++;
    return true;
  }
  Issue fetch(Client &client,Feed &output,const char *id) {
    if(client.cancelled() || output.ended())return Issue::Cancelled;
    auto &profile=client.profile;
    const auto &v=profile.view;
    char url[246],auth[tokenMax+9];
    snprintf(url,sizeof(url),"%s://%s:%u/api/camera_proxy%s/%s%s",v.tls?"https":"http",v.host,unsigned(v.port),
             still?"":"_stream",id,still?"?width=400&height=300":"");
    frame.reset();
    accepted=false;
    esp_http_client_config_t options{};
    options.url=url;
    options.method=HTTP_METHOD_GET;
    options.disable_auto_redirect=true;
    options.max_authorization_retries=-1;
    options.buffer_size_tx=1536;options.buffer_size=3072;
    options.timeout_ms=5200;
    options.user_data=this;
    options.event_handler=event;
    if(v.tls) {
      if(v.custom)options.cert_pem=profile.ca;
      else options.crt_bundle_attach=esp_crt_bundle_attach;
    }
    auto http=esp_http_client_init(&options);
    if(!http)return Issue::Memory;
    auto finish=[&](Issue result){esp_http_client_cleanup(http);return result;};
    snprintf(auth,sizeof(auth),"Bearer %s",profile.token);
    const bool authorized=esp_http_client_set_header(http,"Authorization",auth)==ESP_OK;
    wipe(auth,sizeof(auth));
    if(!authorized || esp_http_client_set_header(http,"Connection","close")!=ESP_OK ||
       esp_http_client_set_header(http,"Accept",still?"image/jpeg":"multipart/x-mixed-replace")!=ESP_OK)
      return finish(Issue::Memory);
    if(esp_http_client_open(http,0)!=ESP_OK) {
      int code=0,flags=0;
      esp_http_client_get_and_clear_last_tls_error(http,&code,&flags);
      return finish(v.tls && (flags || code)?Issue::Certificate:Issue::Connect);
    }
    if(client.cancelled() || output.ended())return finish(Issue::Cancelled);
    const auto size=esp_http_client_fetch_headers(http);
    if(size<0)return finish(Issue::NoPicture);
    const auto code=esp_http_client_get_status_code(http);
    if(code==429)return finish(Issue::Server);
    if(!still && (code==405 || code==415 || code==501 || code==502 || code==503))return finish(Issue::BadVideo);
    if(code!=200)return finish(Detail::status(code,false));
    if(!accepted)return finish(Issue::BadVideo);
    if(still && size>maxJPEG)return finish(Issue::Limit);
    if(esp_http_client_set_timeout_ms(http,900)!=ESP_OK)return finish(Issue::Connect);
    uint32_t last=millis(),total=0;
    while(!client.cancelled() && !output.ended()) {
      if(millis()-last>6500)return finish(Issue::NoPicture);
      const int got=esp_http_client_read(http,client.data,1536);
      if(got==-ESP_ERR_HTTP_EAGAIN)continue;
      if(got<=0)return finish(Issue::NoPicture);
      total+=unsigned(got);
      if(total>32u*1024*1024)return finish(Issue::Limit);
      for(int i=0;i<got;i++) {
        const auto part=frame.feed(uint8_t(client.data[i]));
        if(part==Part::Large)return finish(Issue::Limit);
        if(part==Part::Invalid)return finish(Issue::BadVideo);
        if(part==Part::Complete) {
          if(client.cancelled() || output.ended())return finish(Issue::Cancelled);
          if(!decode(output))return finish(Issue::BadVideo);
          if(still)return finish(Issue::Ok);
          last=millis();frame.reset();
        }
      }
      delay(1);
    }
    return finish(Issue::Cancelled);
  }
  Issue run(Client &client,Feed &output) {
    const auto &v=client.profile.view;
    if(output.tile>=v.count)return Issue::Access;
    const auto &tile=v.tiles[output.tile];
    if(!tile.camera() || tile.control || !domain(tile.entity,false))return Issue::Access;
    if(!tile.still) {
      auto result=fetch(client,output,tile.entity);
      // A stream may be unsupported, progressive, oversized or stalled.
      // Authentication, rate limits and origin errors always stop playback.
      if(result!=Issue::BadVideo && result!=Issue::NoPicture && result!=Issue::Missing &&
         result!=Issue::Limit)return result;
      output.fallback=true;
    }
    still=true;
    while(!client.cancelled() && !output.ended()) {
      auto result=fetch(client,output,tile.entity);
      if(result!=Issue::Ok)return result;
      const uint32_t at=millis();
      while(!client.cancelled() && !output.ended() && millis()-at<stillInterval)delay(40);
    }
    return Issue::Cancelled;
  }
};
inline Issue session(Client &client,Feed &output) {
  void *memory=ps_malloc(sizeof(Decoder));
  if(!memory)return Issue::Memory;
  auto *decoder=new(memory) Decoder;
  auto result=decoder->run(client,output);
  decoder->~Decoder();
  wipe(decoder,sizeof(Decoder));
  free(decoder);
  return result==Issue::Cancelled?Issue::Ok:result;
}
} // namespace Casa::Video
