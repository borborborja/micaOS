#pragma once
// Configuration is loaded from a temporary TLS fixture. No portal here.
struct cJSON {const char *valuestring;int valueint;};
inline bool cJSON_IsString(cJSON*){return false;}
inline bool cJSON_IsNull(cJSON*){return false;}
inline bool cJSON_IsNumber(cJSON*){return false;}
inline cJSON *cJSON_GetObjectItemCaseSensitive(cJSON*,const char*){return nullptr;}
