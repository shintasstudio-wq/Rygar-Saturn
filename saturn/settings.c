/* Small, checksummed options file; only the internal backup device is used. */
#include <yaul.h>
#include <bup.h>
#include <string.h>
#include "console.h"
#include "settings_codec.h"
#include "resources.h"
static unsigned available,status,pending,age;
static rygar_settings_data_t desired;
static volatile struct {uint32_t magic[2],loaded,writes,errors,last_result,max_ticks,difficulty,lives_index,language,bezel_enabled,bezel_style;} probe={.magic={0x52594753,0x41564521}};
static bup_t *const work=(bup_t *)(0x00200000UL+RYGAR_BACKUP_WORK_OFFSET);
_Static_assert(sizeof(bup_t)==24576,"Unexpected BIOS backup workspace");
_Static_assert(RYGAR_BACKUP_WORK_OFFSET+sizeof(bup_t)<=RYGAR_ENDING_OFFSET,"Backup overlaps diagnostics or audio");
unsigned rygar_settings_status(void){return status;}
static void write_settings(void)
{
 uint8_t data[20];rygar_settings_encode(data,&desired);
 bup_directory_t entry={.filename="RYGARCFG",.comment="SETTINGS",.language=BUP_LANG_ENGLISH,.data_size=sizeof data};
 smpc_time_dec_t now;smpc_rtc_time_bcd_from(smpc_rtc_time_get(),&now);
 bup_date_t date={.year=now.year>=1980&&now.year<=2079?now.year-1980:0,.month=now.month>=1&&now.month<=12?now.month:1,.day=now.day>=1&&now.day<=31?now.day:1,.hour=now.hours<24?now.hours:0,.minute=now.minutes<60?now.minutes:0,.week=now.week_day<7?now.week_day:0};
 entry.date=bup_date_set(&date);
 const uint16_t begin=cpu_frt_count_get();
 bup_status_t result=bup_write(BUP_DEVICE_INTERNAL,&entry,data,BUP_WRITE_MODE_OVERWRITE);
 if(result==BUP_OK)result=bup_verify(BUP_DEVICE_INTERNAL,entry.filename,data);
 unsigned elapsed=(uint16_t)(cpu_frt_count_get()-begin);if(elapsed>probe.max_ticks)probe.max_ticks=elapsed;
 probe.last_result=result;pending=0;
 if(result==BUP_OK){status=1;probe.writes++;}else{status=result==BUP_NOT_ENOUGH_MEMORY?4:5;probe.errors++;}
}
void rygar_settings_init(void)
{
 bup_devices_t devices;memset(&devices,0,sizeof devices);bup_init(work,&devices);cpu_cache_purge();
 bup_stat_t info;bup_status_t result=bup_status(BUP_DEVICE_INTERNAL,20,&info);probe.last_result=result;
 if(result!=BUP_OK){status=3;rygar_console_settings_get(&desired);return;}
 available=1;bup_directory_t entry;memset(&entry,0,sizeof entry);
 int32_t count=bup_dir(BUP_DEVICE_INTERNAL,"RYGARCFG",1,&entry);
 if(count==1&&entry.data_size==20){
  uint8_t data[20];rygar_settings_data_t loaded;
  result=bup_read(BUP_DEVICE_INTERNAL,"RYGARCFG",data);probe.last_result=result;
  if(result==BUP_OK&&rygar_settings_decode(&loaded,data)&&rygar_console_settings_set(&loaded)){status=1;probe.loaded=1;}
  else{status=5;probe.errors++;}
 }else if(count!=0){status=5;probe.errors++;}
 rygar_console_settings_get(&desired);
 probe.difficulty=desired.difficulty;probe.lives_index=desired.lives_index;probe.language=desired.language;probe.bezel_enabled=desired.bezel_enabled;probe.bezel_style=desired.bezel_style;
}
void rygar_settings_update(unsigned work_ticks)
{
 rygar_settings_data_t current;rygar_console_settings_get(&current);
 probe.difficulty=current.difficulty;probe.lives_index=current.lives_index;probe.language=current.language;probe.bezel_enabled=current.bezel_enabled;probe.bezel_style=current.bezel_style;
 if(memcmp(&current,&desired,sizeof current)){desired=current;pending=1;age=0;if(available)status=2;}
 if(!available||!pending)return;
 age++;
 /* Coalesce button changes and use frames with ample CPU slack. No backup
  * operation is performed on every gameplay frame or every held shoulder. */
 unsigned state=rygar_console_state();
 unsigned force=state==CONSOLE_TITLE||state==CONSOLE_STARTING||rygar_console_paused();
 if((age>=30||force)&&work_ticks<6U*210U)write_settings();
}
