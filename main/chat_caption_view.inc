/* Two lines share the streaming title font and its UTF-8 layout. */
static void caption_line(painter *d,const char *text,int y,uint16_t bg)
{
    (void)bg;text_run(d,114,435,y,text,MB_CAPTION_BYTES-1,2,false);
}
bool mb_draw_captions(uint16_t *pixels,const uint8_t *art,size_t size,
                      const mb_view_t *v,const mb_caption_lines_t *captions)
{
    if(!pixels || !art || size<MB_ATLAS_BYTES || !v || !captions ||
       !v->caption_enabled || !v->caption_visible || !mb_role_visible(v) ||
       !mb_caption_any(captions))return false;
    painter d={.p=pixels,.art=art};
    const uint16_t background=RGB(0x15243A),divider=RGB(0x314560);
    box(&d,26,MB_CAPTION_TOP,428,112,22,background);
    int y=375;
    const bool both=captions->line[MB_CAPTION_USER][0] && captions->line[MB_CAPTION_BOT][0];
    for(unsigned i=0;i<2;i++){
        if(!captions->line[i][0])continue;
        uint16_t color=i?MINT:SUNSET;
        if(!both)y=400;
        box(&d,42,y-10,56,26,13,RGB(0x20334C));
        label(&d,i?MB_CAPTION_XZ:MB_CAPTION_YOU,70,y+3,color);
        caption_line(&d,captions->line[i],y,background);
        if(both && i==0){row(&d,46,413,388,divider);y=430;}
    }
    return !d.failed;
}
