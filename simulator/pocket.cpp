// Android's offline workshop uses only the isolated MICA2 preview. No
// simulator controls, storage, radio, microphone or user data are exported.
#define MICA_SIM
#include "board.h"
#define API(name) extern "C" __attribute__((export_name(#name)))
API(init) void init(uint32_t epoch,int){hostTime=epoch;}
#include "preview.h"
