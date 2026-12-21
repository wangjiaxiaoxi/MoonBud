#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../xz_protocol.h"

static bool apply(xz_config_t *cfg, const char *body) { return xz_load(cfg,body,strlen(body)); }
static char *mock_call(const char *json, int *card)
{
    cJSON *request=xz_json(json,strlen(json)); assert(request);
    char *reply=xz_mcp(request,"session-1",card);
    cJSON_Delete(request);
    if (reply) {
        cJSON *decoded=xz_json(reply,strlen(reply)); assert(decoded);
        assert(!strcmp(xz_str(decoded,"type"),"mcp"));
        cJSON_Delete(decoded);
    }
    return reply;
}

int main(void)
{
    xz_config_t cfg;
    assert(!apply(&cfg,"{}"));
    assert(!apply(&cfg,"{\"xiaozhi_enabled\":false,\"wifi_ssid\":\"demo\",\"wifi_password\":\"not-real\"}"));
    assert(!apply(&cfg,"{\"xiaozhi_enabled\":true,\"wifi_ssid\":\"demo\",\"wifi_password\":\"not-real\",\"websocket_url\":\"ws://bad/\"}"));
    assert(!apply(&cfg,"{\"xiaozhi_enabled\":true,\"wifi_ssid\":\"demo\",\"wifi_password\":\"not-real\",\"websocket_url\":\"wss://example.org/\",\"access_token\":\"abc\\r\\nheader\"}"));
    assert(apply(&cfg,"{\"xiaozhi_enabled\":true,\"wifi_ssid\":\"demo\",\"wifi_password\":\"not-real\"}"));
    assert(!strcmp(cfg.ota,XZ_DEFAULT_OTA) && !cfg.url[0]);
    char code[XZ_MAX_BINDING+1]; bool poll;
    const char *pending="{\"activation\":{\"code\":\"004271\",\"challenge\":\"dummy\"},\"websocket\":{\"url\":\"wss://api.tenclass.net/xiaozhi/v1/\"}}";
    assert(xz_ota(&cfg,pending,strlen(pending),code,&poll)==XZ_PENDING);
    assert(poll && !strcmp(code,"004271") && !cfg.url[0]);
    const char *bad="{\"activation\":{\"code\":\"abc\"}}";
    assert(xz_ota(&cfg,bad,strlen(bad),code,&poll)==XZ_INVALID);
    const char *bound="{\"websocket\":{\"url\":\"wss://api.tenclass.net/xiaozhi/v1/\",\"token\":\"mock\",\"version\":3},\"firmware\":{\"force\":1}}";
    assert(xz_ota(&cfg,bound,strlen(bound),code,&poll)==XZ_BOUND);
    assert(!strcmp(cfg.url,"wss://api.tenclass.net/xiaozhi/v1/") && cfg.version==3);
    assert(!xz_json("{\"a\":1}x",8));
    const char *deep="{\"a\":[[[[[[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]]]]}";
    assert(!xz_json(deep,strlen(deep)));
    assert(!xz_valid_session("bad\"}"));
    const char *events[]={
        "{\"type\":\"llm\",\"session_id\":\"session-1\",\"emotion\":\"happy\"}",
        "{\"type\":\"llm\",\"session_id\":\"session-1\",\"emotion\":\"sad\"}",
        "{\"type\":\"llm\",\"session_id\":\"session-1\",\"emotion\":\"unknown\",\"text\":\"happy\"}",
        "{\"type\":\"llm\",\"session_id\":\"session-2\",\"emotion\":\"happy\"}",
        "{\"type\":\"stt\",\"session_id\":\"session-1\",\"emotion\":\"sad\"}",
        "{\"type\":\"llm\",\"emotion\":\"loving\"}"
    };
    const vl_emotion_t expected[]={VL_HAPPY,VL_SAD,VL_NEUTRAL};
    for(size_t i=0;i<sizeof(events)/sizeof(events[0]);i++){
        cJSON *event=xz_json(events[i],strlen(events[i]));
        assert(event);
        vl_emotion_t face=VL_CONFUSED;
        bool accepted=xz_emotion(event,"session-1",&face);
        assert(accepted==(i<3));
        assert(face==(accepted?expected[i]:VL_CONFUSED));
        cJSON_Delete(event);
    }
    puts("OK: reply emotions bound to active LLM session, unknown values neutral, no transcript actions");
    const char *ignore[]={
        "{\"type\":\"stt\",\"text\":\"教我日，不是月\"}",
        "{\"type\":\"stt\",\"text\":\"教我月，不是日\"}",
        "{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"月亮的月。\"}",
        "{\"type\":\"stt\",\"text\":\"我看到了月亮\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"月\"}}}}",
        "{\"type\":\"mcp\",\"session_id\":\"another\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"月\"}}}}",
    };
    for (size_t i=0;i<sizeof(ignore)/sizeof(ignore[0]);i++) {
        int idx=0;
        cJSON *doc=xz_json(ignore[i],strlen(ignore[i])); assert(doc);
        assert(!xz_handle_tool(doc,"session-1",&idx));
        assert(idx==-1);
        cJSON_Delete(doc);
    }
    const char *wrong_host="{\"websocket\":{\"url\":\"wss://api.tenclass.net.evil.invalid/xiaozhi/v1/\"}}";
    assert(xz_ota(&cfg,wrong_host,strlen(wrong_host),code,&poll)==XZ_INVALID);
    const char *no_session="{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"月\"}}}}";
    cJSON *unbound=xz_json(no_session,strlen(no_session));
    int absent=-1;
    assert(unbound && !xz_handle_tool(unbound,"session-1",&absent) && absent==-1);
    cJSON_Delete(unbound);
    const char *valid="{\"type\":\"mcp\",\"session_id\":\"session-1\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"日\"}}}}";
    int idx=-1;
    cJSON *doc=xz_json(valid,strlen(valid)); assert(doc);
    char *accepted=xz_handle_tool(doc,"session-1",&idx);
    assert(accepted && idx==1);
    free(accepted); cJSON_Delete(doc);
    int selected=-1;
    char *reply=mock_call("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\"}",&selected);
    assert(reply && strstr(reply,"2024-11-05")); free(reply);
    reply=mock_call("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}",&selected);
    assert(reply && strstr(reply,"self.learning.show_hanzi") && strstr(reply,VL_HANZI_LIST));
    assert(strlen(VL_HANZI_LIST)==3*VL_CARD_COUNT);
    free(reply);
    for (int i=0; i<VL_CARD_COUNT; ++i) {
        char request[320];
        snprintf(request,sizeof request,"{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"%s\"}}}",vl_cards[i].glyph);
        reply=mock_call(request,&selected);
        assert(reply && selected==i && strstr(reply,"已展示"));
        free(reply);
    }
    const char *bad_args[]={"{\"hanzi\":\"陌\"}","{\"hanzi\":\"月\",\"pictures\":false}","{\"hanzi\":\"\"}","{\"hanzi\":1}","{\"hanzi\":\"月\\u0000日\"}"};
    for(size_t i=0; i<sizeof(bad_args)/sizeof(*bad_args); ++i) {
        char request[320];
        snprintf(request,sizeof request,"{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":%s}}",bad_args[i]);
        if(strstr(bad_args[i],"\\u0000")) {assert(!xz_json(request,strlen(request)));continue;}
        reply=mock_call(request,&selected);
        assert(reply && selected==-1 && strstr(reply,"-32602")); free(reply);
    }
    printf("OK: MCP list + explicit calls for all %d glyphs, no foreign card or settings argument.\n",VL_CARD_COUNT);
    reply=mock_call("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"月\"}}}",&selected);
    assert(reply && selected==0 && strstr(reply,"已展示")); free(reply);
    reply=mock_call("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"self.learning.show_hanzi\",\"arguments\":{\"hanzi\":\"猫咪\"}}}",&selected);
    assert(reply && selected==-1 && strstr(reply,"-32602")); free(reply);
    reply=mock_call("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"self.camera.open\",\"arguments\":{\"hanzi\":\"月\"}}}",&selected);
    assert(reply && selected==-1 && strstr(reply,"-32602")); free(reply);
    for(int v=1;v<=3;v++) {
        uint8_t packet[80]={0};
        size_t off=xz_header(v,packet,64);
        assert(off==(v==1?0:v==2?16:4));
        size_t len=off+64;
        uint8_t *p=packet;
        assert(xz_unframe(v,&p,&len) && p==packet+off && len==64);
        if (v>1) {
            p=packet;len=off+64;packet[off-1]=90;
            assert(!xz_unframe(v,&p,&len));
        }
    }
    puts("OK: XiaoZhi opt-in, secure endpoint and OTA state, STT/TTS ignored incl. negations and wrong session, legacy MCP tool and invalid cases, Opus framing v1-v3.");
    return 0;
}
