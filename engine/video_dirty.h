/* Renderer work queues. These do not replace any original arcade RAM. */
static inline void rygar_video_mark(rygar_machine_t *m,uint16_t a) {
    if(a>=0xd000 && a<0xe000) {
        unsigned id;
        if(a<0xd800){id=(a-0xd000)&1023;m->video_dirty|=4;}
        else if(a<0xdc00){id=1024+((a-0xd800)&511);m->video_dirty|=1;}
        else {id=1536+((a-0xdc00)&511);m->video_dirty|=2;}
        if(!m->tile_dirty[id]){m->tile_dirty[id]=1;m->tile_list[m->tile_count++]=id;}
    } else if(a>=0xe800 && a<0xf000) {
        unsigned id=(a-0xe800)>>1;m->video_dirty|=8;
        if(!m->palette_dirty[id]){m->palette_dirty[id]=1;m->palette_list[m->palette_count++]=id;}
    }
}
static inline void rygar_video_clear(rygar_machine_t *m) {
    for(unsigned i=0;i<m->tile_count;i++)m->tile_dirty[m->tile_list[i]]=0;
    for(unsigned i=0;i<m->palette_count;i++)m->palette_dirty[m->palette_list[i]]=0;
    m->tile_count=m->palette_count=0;m->video_dirty=0;
}
