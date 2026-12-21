#pragma once
#include "ne_model.h"
#include "src/libs/qrcode/qrcodegen.h"

static inline bool ne_make_qr(ne_view_t *screen,const char *link)
{
    uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)],qr[sizeof tmp];
    if(!qrcodegen_encodeText(link,tmp,qr,qrcodegen_Ecc_MEDIUM,1,10,qrcodegen_Mask_AUTO,true))
        return false;
    *screen=(ne_view_t){.state=NE_SCAN,.side=qrcodegen_getSize(qr)};
    if(!ne_valid(screen))return false;
    for(int y=0;y<screen->side;y++)for(int x=0;x<screen->side;x++){
        unsigned bit=y*screen->side+x;
        if(qrcodegen_getModule(qr,x,y))screen->modules[bit/8]|=1u<<(bit%8);
    }
    return true;
}
