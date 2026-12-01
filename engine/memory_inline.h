/* Included by z80.h after the machine type, only in the block translation. */
#if defined(RYGAR_NATIVE_LOGIC) && defined(RYGAR_HOT_MEMORY)
static __attribute__((noinline,unused)) uint8_t rygar_read_slow(rygar_machine_t *m,uint16_t a)
#else
static inline uint8_t rygar_read(rygar_machine_t *m,uint16_t a)
#endif
{
    if(a<0xc000)return m->rom[a];
    if(a<0xf000)return m->ram[a-0xc000];
    if(a<0xf800)return m->bank_data[(unsigned)m->bank*0x800+(a&0x7ff)];
    if(a<0xf810) {
#if defined(RYGAR_NATIVE_LOGIC) && !defined(RYGAR_TEST_INPUTS)
        return m->inputs[a&15];
#else
        return rygar_test_input_read(m,a);
#endif
    }
    return 255;
}
#if defined(RYGAR_NATIVE_LOGIC) && defined(RYGAR_HOT_MEMORY)
static __attribute__((noinline,unused)) void rygar_write_slow(rygar_machine_t *m,uint16_t a,uint8_t v)
#else
static inline void rygar_write(rygar_machine_t *m,uint16_t a,uint8_t v)
#endif
{
#ifndef RYGAR_NATIVE_LOGIC
    m->writes++;
#endif
    if(a>=0xc000&&a<0xf000) {
        if(a<0xd000 || (a>=0xe000&&a<0xe800))m->ram[a-0xc000]=v;
        else if(m->ram[a-0xc000]!=v) {
            m->ram[a-0xc000]=v;rygar_video_mark(m,a);
        }
    }
    else if(a>=0xf800&&a<=0xf807){m->video[a&7]=v;if(a==0xf806){m->sound=v;
#ifdef RYGAR_CD_AUDIO
        rygar_audio_command(v);
#endif
    }}
    else if(a==0xf808)m->bank=v>>3;
}

#if defined(RYGAR_NATIVE_LOGIC) && defined(RYGAR_HOT_MEMORY)
/* The actor working RAM has no I/O or dirty-map side effects. Keep this
 * frequent path at the call site; all other accesses retain the full handler. */
static inline __attribute__((always_inline)) uint8_t rygar_read(rygar_machine_t *m,uint16_t a)
{
    if((unsigned)(a-0xc000)<0x3000U)return m->ram[a-0xc000];
    return rygar_read_slow(m,a);
}
static inline void rygar_write(rygar_machine_t *m,uint16_t a,uint8_t v)
{
    rygar_write_slow(m,a,v);
}
#endif

#if defined(RYGAR_NATIVE_LOGIC) && defined(RYGAR_HOT_MEMORY)
static inline __attribute__((always_inline)) void rygar_actor_write(rygar_machine_t *m,uint16_t a,uint8_t v)
{
    if((a&0xf000)==0xc000)m->ram[a-0xc000]=v;
    else rygar_write(m,a,v);
}
#else
#define rygar_actor_write rygar_write
#endif

/* Whole-byte-copy routines recovered from the hot paths. Only contiguous,
 * side-effect-free ROM/RAM spans qualify. Forward overlap intentionally follows
 * Z80 transfer order (a memcpy/memmove replacement would not always match).
 */
static inline int rygar_copy_span(rygar_machine_t *m,unsigned src,unsigned dst,
                                 unsigned n,uint8_t *last)
{
    if(!n || dst<0xc000 || dst+n>0xf000)return 0;
    const uint8_t *source;
    if(src<0xc000 && src+n<=0xc000)source=m->rom+src;
    else if(src>=0xc000 && src+n<=0xf000)source=m->ram+src-0xc000;
    else if(src>=0xf000 && src+n<=0xf800)source=m->bank_data+(unsigned)m->bank*0x800+(src&0x7ff);
    else return 0;
    uint8_t *dest=m->ram+dst-0xc000;
    uint8_t v=0;
    if(dst+n<=0xd000 || (dst>=0xe000&&dst+n<=0xe800)) {
        for(unsigned i=0;i<n;i++){v=source[i];dest[i]=v;}
    } else {
        for(unsigned i=0;i<n;i++){v=source[i];if(dest[i]!=v){dest[i]=v;rygar_video_mark(m,dst+i);}}
    }
    *last=v;
#ifndef RYGAR_NATIVE_LOGIC
    m->writes+=n;
#endif
    return 1;
}

/* Six useful bytes per eight-byte Tecmo sprite entry. Validate the complete
 * source window once, then execute the original forward byte order in C. */
static inline int rygar_sprite_rows(rygar_machine_t *m,unsigned src,unsigned dst,
                                    unsigned rows,unsigned stride,uint8_t *last)
{
    unsigned span=rows*stride;
    if(!rows || dst<0xe000 || dst+rows*8>0xe800)return 0;
    const uint8_t *source;
    if(src<0xc000 && src+span<=0xc000)source=m->rom+src;
    else if(src>=0xc000 && src+span<=0xf000)source=m->ram+src-0xc000;
    else if(src>=0xf000 && src+span<=0xf800)source=m->bank_data+(unsigned)m->bank*0x800+(src&0x7ff);
    else return 0;
    uint8_t *dest=m->ram+dst-0xc000,v=0;
    for(unsigned row=0;row<rows;row++) {
        for(unsigned col=0;col<6;col++){v=source[col];dest[col]=v;}
        source+=stride;dest+=8;
    }
    *last=v;return 1;
}
