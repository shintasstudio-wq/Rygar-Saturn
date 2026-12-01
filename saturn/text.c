#include "text.h"
#include <string.h>
/* Fixed locations recovered from original text routines, keeping each reveal. */
static const struct {uint8_t row,column,width;const char *english,*spanish;} lines[]={
 {7,2,29,"4.5 BILLION YEARS HAVE PASSED","HACE 4.500 MILLONES DE AÑOS"},
 {9,2,28,"   SINCE EARTH'S CREATION.","SE CREÓ LA TIERRA."},
 {11,2,28," MANY DOMINATORS HAVE RULED","MUCHOS SEÑORES LA GOBERNARON"},
 {13,2,28," IN ALL THEIR GLORY,BUT TIME","EN TODA SU GLORIA, PERO EL"},
 {15,2,28,"  WAS THEIR GREATEST ENEMY","TIEMPO FUE SU PEOR ENEMIGO"},
 {17,2,28,"AND IT DEFEATED THEIR REIGN.","Y PUSO FIN A SU REINADO."},
 {19,2,28,"  AND NOW,A NEW DOMINATOR'S","AHORA COMIENZA EL REINADO"},
 {21,2,28," REIGN BEGINS...............","DE UN NUEVO SEÑOR..."},
 {7,2,28,"    PEACE HAS AGAIN COME","LA PAZ HA VUELTO"},
 {9,2,28,"        TO THE WORLD.","AL MUNDO."},
 {11,2,28,"  A NEW RESURRECTED THREAT","UNA NUEVA AMENAZA"},
 {13,2,28,"  MAY AGIAN CHALLENGE YOU.","PODRÍA VOLVER A DESAFIARTE."},
 {8,6,20,"THANK YOU VERY MUCH!","¡MUCHAS GRACIAS!"},
 {11,9,14,"CAN YOU ACCEPT","¿ACEPTAS"},
 {14,7,18,"FURTHER CHALLENGE?","OTRO DESAFÍO?"},
 {17,10,13,"THE PRODUCERS","LOS CREADORES"},
};
static unsigned decode(const char **text)
{
 unsigned c=(uint8_t)*(*text)++;
 if(c<128)return c;
 unsigned d=(uint8_t)*(*text)++;
 if(c==0xc3){switch(d){case 0x81:return 1024;case 0x89:return 1025;case 0x8d:return 1026;case 0x93:return 1027;case 0x9a:return 1028;case 0x91:return 1029;}}
 if(c==0xc2 && d==0xbf)return 1030;
 if(c==0xc2 && d==0xa1)return 1031;
 return '?';
}
unsigned rygar_text_row(const uint8_t *ram,unsigned row,uint16_t codes[32],uint8_t attrs[32])
{
 unsigned match=0,revealed=0,ink_column=0;
 for(unsigned i=0;i<sizeof(lines)/sizeof(*lines);i++) {
  if(row!=lines[i].row)continue;
  const uint8_t *p=ram+0x1000+row*32+lines[i].column;
  unsigned length=strlen(lines[i].english),valid=1,ink=0,prefix=0;
  for(unsigned j=0;j<length;j++) {
   unsigned ch=p[j],wanted=(uint8_t)lines[i].english[j];
   if(ch!=wanted && ch!=0 && ch!=1 && ch!=32){valid=0;break;}
   if(ch==wanted && ch!=32) {
    if(ram[0x1400+row*32+lines[i].column+j]&3){valid=0;break;}
    if(!ink)ink_column=lines[i].column+j;
    ink++;
   }
  }
  for(unsigned x=2;x<31;x++)if(x<lines[i].column||x>=lines[i].column+lines[i].width) {
   unsigned ch=ram[0x1000+row*32+x];
   if(ch>32&&ch<127&&!(ram[0x1400+row*32+x]&3))valid=0;
  }
  if(!valid||!ink)continue;
  while(prefix<length && p[prefix]==(uint8_t)lines[i].english[prefix])prefix++;
  unsigned letters=0;for(unsigned j=0;j<prefix;j++)if(lines[i].english[j]!=' ')letters++;
  /* A suffix left during erasure is blanked, never shown back in English. */
  revealed=letters?prefix:0;match=i+1;if(letters)break;
 }
 static const uint8_t ending[]={0x14,0x15,0x18,0x19,0x1c,0x1d,0x3f,0x3f,0x1c,0x1d,0x20,0x21,0x24,0x25};
 unsigned fin=(row==14||row==15) && !memcmp(ram+0x1000+14*32+9,ending,sizeof ending);
 if(!match&&!fin)return 0;
 for(unsigned x=0;x<32;x++){attrs[x]=ram[0x1400+row*32+x];codes[x]=ram[0x1000+row*32+x]+((attrs[x]&3)<<8);}
 if(fin) {
  unsigned attr=ram[0x1400+row*32+9];
  for(unsigned x=9;x<23;x++){codes[x]=32;attrs[x]=attr;}
  for(unsigned letter=0;letter<3;letter++)for(unsigned x=0;x<2;x++)codes[13+letter*2+x]=1032+letter*4+(row-14)*2+x;
  return 17;
 }
 unsigned i=match-1,n=0;const char *p=lines[i].spanish;
 uint16_t translated[28];while(*p&&n<28)translated[n++]=decode(&p);
 unsigned left=lines[i].column+(lines[i].width-n)/2;
 unsigned attr=ram[0x1400+row*32+ink_column];
 for(unsigned x=lines[i].column;x<lines[i].column+lines[i].width;x++){codes[x]=32;attrs[x]=attr;}
 unsigned shown=(n*revealed+strlen(lines[i].english)-1)/strlen(lines[i].english);
 for(unsigned x=0;x<shown;x++)codes[left+x]=translated[x];
 return match;
}
