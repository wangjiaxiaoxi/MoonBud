#include "xz_protocol.h"
#include <stdio.h>
#include <stdlib.h>

static const cJSON *field(const cJSON *obj, const char *name)
{
    return cJSON_GetObjectItemCaseSensitive(obj,name);
}

const char *xz_str(const cJSON *obj, const char *name)
{
    const cJSON *value=field(obj,name);
    return cJSON_IsString(value) ? value->valuestring : "";
}

/* Reserve stack headroom for the ESP task. cJSON's generic depth limit is far
   higher than the protocol needs. Ignore braces inside quoted strings. */
cJSON *xz_json(const char *text, size_t n)
{
    if (!text || !n || n>XZ_MAX_JSON || memchr(text,'\0',n)) return NULL;
    int depth=0;
    bool quoted=false;
    for (size_t i=0; i<n; i++) {
        char c=text[i];
        if (quoted && c=='\\') {
            if (i+5<n && !memcmp(text+i+1,"u0000",5)) return NULL;
            ++i;
        } else if (c=='"') quoted=!quoted;
        else if (!quoted && (c=='[' || c=='{')) {
            if (++depth>14) return NULL;
        } else if (!quoted && (c==']' || c=='}')) {
            if (--depth<0) return NULL;
        }
    }
    if (quoted || depth) return NULL;
    const char *end=NULL;
    cJSON *root=cJSON_ParseWithLengthOpts(text,n,&end,false);
    if (!root) return NULL;
    while (end<text+n && (*end==' ' || *end=='\r' || *end=='\n' || *end=='\t')) ++end;
    if (end != text+n || !cJSON_IsObject(root)) { cJSON_Delete(root); return NULL; }
    return root;
}

static bool safe_copy(char *out, size_t size, const char *value)
{
    if (strlen(value)>=size) return false;
    for (const unsigned char *p=(const unsigned char *)value; *p; ++p)
        if (*p<32 || *p==127) return false;
    memcpy(out,value,strlen(value)+1);
    return true;
}

bool xz_official_wss(const char *url)
{
    return url && !strcmp(url,"wss://api.tenclass.net/xiaozhi/v1/");
}
static bool set_endpoint(xz_config_t *cfg, const char *url, const char *token, const cJSON *version)
{
    if (!xz_official_wss(url) ||
        !safe_copy(cfg->url,sizeof(cfg->url),url) || !safe_copy(cfg->token,sizeof(cfg->token),token)) return false;
    if (version && (!cJSON_IsNumber(version) || version->valueint!=version->valuedouble)) return false;
    cfg->version=version?version->valueint:1;
    return cfg->version>=1 && cfg->version<=3;
}

bool xz_load(xz_config_t *cfg, const char *text, size_t n)
{
    memset(cfg,0,sizeof(*cfg));
    if (n>=3 && !memcmp(text,"\xef\xbb\xbf",3)) { text+=3; n-=3; }
    cJSON *root=xz_json(text,n);
    if (!root) return false;
    const char *ota=xz_str(root,"ota_url"), *url=xz_str(root,"websocket_url");
    bool ok=cJSON_IsTrue(field(root,"xiaozhi_enabled")) &&
        safe_copy(cfg->ssid,sizeof(cfg->ssid),xz_str(root,"wifi_ssid")) && cfg->ssid[0] &&
        safe_copy(cfg->password,sizeof(cfg->password),xz_str(root,"wifi_password")) &&
        strlen(cfg->password)>=8;
    if (ok && field(root,"websocket_url")) {
        ok=set_endpoint(cfg,url,xz_str(root,"access_token"),field(root,"protocol_version"));
    } else if (ok) {
        if (!field(root,"ota_url")) ota=XZ_DEFAULT_OTA;
        ok=!strcmp(ota,XZ_DEFAULT_OTA) && safe_copy(cfg->ota,sizeof(cfg->ota),ota);
    }
    cJSON_Delete(root);
    if (!ok) memset(cfg,0,sizeof(*cfg));
    return ok;
}

xz_step_t xz_ota(xz_config_t *cfg, const char *text, size_t n, char code[XZ_MAX_BINDING+1], bool *poll)
{
    cJSON *root=xz_json(text,n);
    xz_step_t result=XZ_INVALID;
    code[0]=0; *poll=false;
    if (!root) return result;
    const cJSON *act=field(root,"activation"), *ws=field(root,"websocket");
    if (cJSON_IsObject(act)) {
        const char *digits=xz_str(act,"code");
        if (strlen(digits)>=4 && strlen(digits)<=XZ_MAX_BINDING &&
            strspn(digits,"0123456789")==strlen(digits)) {
            memcpy(code,digits,strlen(digits)+1);
            *poll=xz_str(act,"challenge")[0]!='\0';
            result=XZ_PENDING;
        }
    } else if ((!act || cJSON_IsNull(act)) && cJSON_IsObject(ws) &&
               set_endpoint(cfg,xz_str(ws,"url"),xz_str(ws,"token"),field(ws,"version"))) {
        result=XZ_BOUND;
    }
    cJSON_Delete(root);
    if (result!=XZ_BOUND) { cfg->url[0]=0; cfg->token[0]=0; }
    return result;
}

bool xz_valid_session(const char *session)
{
    return session && strlen(session)<96 &&
        strspn(session,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_.:")==strlen(session);
}

static int exact(const char *glyph)
{
    if (!glyph || !*glyph) return -1;
    for (int i=0; i<VL_CARD_COUNT; ++i) if (!strcmp(glyph,vl_cards[i].glyph)) return i;
    return -1;
}

bool xz_emotion(const cJSON *doc, const char *session, vl_emotion_t *out)
{
    if (!xz_valid_session(session) || !*session || strcmp(xz_str(doc,"session_id"),session) ||
        strcmp(xz_str(doc,"type"),"llm")) return false;

    static const struct { const char *name; vl_emotion_t face; } expressions[]={
        {"happy",VL_HAPPY}, {"laughing",VL_HAPPY}, {"funny",VL_HAPPY},
        {"sad",VL_SAD}, {"crying",VL_SAD}, {"embarrassed",VL_SAD},
        {"surprised",VL_SURPRISED}, {"shocked",VL_SURPRISED},
        {"confused",VL_CONFUSED}, {"thinking",VL_CONFUSED},
        {"loving",VL_LOVING}, {"kissy",VL_LOVING}, {"sleepy",VL_SLEEPY}
    };
    const char *name=xz_str(doc,"emotion");
    *out=VL_NEUTRAL;
    for (size_t i=0;i<sizeof(expressions)/sizeof(expressions[0]);i++){
        if (!strcmp(name,expressions[i].name)){
            *out=expressions[i].face;
            break;
        }
    }
    return true;
}

/* Speech transcripts are data, never display commands. Only an explicit
   device-tool request can change a lesson. Honor the active session. */
char *xz_handle_tool(const cJSON *envelope, const char *session, int *card)
{
    *card=-1;
    const char *id=xz_str(envelope,"session_id");
    if (!xz_valid_session(session) || !session[0] || (id[0] && strcmp(id,session)) ||
        strcmp(xz_str(envelope,"type"),"mcp")) return NULL;
    const cJSON *payload=field(envelope,"payload");
    if(!strcmp(xz_str(payload,"method"),"tools/call") && strcmp(id,session))return NULL;
    return xz_mcp(payload,session,card);
}

/* Advertise legacy MCP only, allowing dual-version hosts to fall back on -32601.
   No camera, volume, network, system or general-purpose execution tools. */
char *xz_mcp(const cJSON *payload, const char *session, int *card)
{
    *card=-1;
    if (!xz_valid_session(session) || strcmp(xz_str(payload,"jsonrpc"),"2.0")) return NULL;
    const char *method=xz_str(payload,"method");
    const cJSON *id=field(payload,"id"), *params=field(payload,"params");
    if (!cJSON_IsNumber(id) || id->valuedouble!=id->valueint) return NULL;
    const char *body=NULL;
    if (!strcmp(method,"initialize")) {
        body="\"result\":{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},"
             "\"serverInfo\":{\"name\":\"MoonBud\",\"version\":\"1.0\"}}";
    } else if (!strcmp(method,"tools/list")) {
        body="\"result\":{\"tools\":[{\"name\":\"self.learning.show_hanzi\","
             "\"description\":\"在机器人屏幕上显示一个大字。教字时调用。支持：" VL_HANZI_LIST "\","
             "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"hanzi\":{\"type\":\"string\","
             "\"description\":\"一个支持的汉字\"}},\"required\":[\"hanzi\"],\"additionalProperties\":false}}]}";
    } else if (!strcmp(method,"tools/call")) {
        const cJSON *args=field(params,"arguments");
        if (!strcmp(xz_str(params,"name"),"self.learning.show_hanzi") &&
            cJSON_IsObject(args) && cJSON_GetArraySize(args)==1)
            *card=exact(xz_str(args,"hanzi"));
        body=*card>=0 ? "\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"已展示\"}],\"isError\":false}"
                     : "\"error\":{\"code\":-32602,\"message\":\"Unsupported tool or character\"}";
    } else {
        body="\"error\":{\"code\":-32601,\"message\":\"Method not found\"}";
    }
    const char *format="{\"session_id\":\"%s\",\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%d,%s}}";
    const size_t cap=strlen(format)+strlen(session)+strlen(body)+24;
    char *response=malloc(cap);
    if (!response) { *card=-1; return NULL; }
    snprintf(response,cap,format,session,id->valueint,body);
    return response;
}

size_t xz_header(int version, uint8_t out[16], size_t n)
{
    size_t off=version==2?16u:(version==3?4u:0u);
    if (off) {
        memset(out,0,off);
        if (version==2) out[1]=2;
        out[off-2]=(uint8_t)(n>>8); out[off-1]=(uint8_t)n;
    }
    return off;
}

bool xz_unframe(int version, uint8_t **data, size_t *length)
{
    if (version<1 || version>3) return false;
    size_t off=version==2?16u:(version==3?4u:0u);
    const uint8_t *p=*data;
    if (*length<=off || *length>off+XZ_MAX_OPUS) return false;
    if (version==2 && (p[0] || p[1]!=2 || p[2] || p[3] || p[12] || p[13])) return false;
    if (version==3 && p[0]) return false;
    if (off && ((size_t)p[off-2]*256+p[off-1])!=*length-off) return false;
    *data+=off; *length-=off;
    return true;
}
