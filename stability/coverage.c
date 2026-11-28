/* Replay all 12 level entrances using a synthetic unlocked save, plus options.
 * The unlock exists only in this test process; no release game behavior changes. */
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
extern uint8_t game_test_peek(uint16_t);
#ifdef GB_AOT_COUNT
extern unsigned long long gb_aot_hits,gb_aot_misses;
#endif
static int16_t audio[AUDIO_FRAMES_MAX*2];
static unsigned long frames;
static uint32_t video=2166136261u,sound=2166136261u;
static int no_hash;
static void step(uint8_t b){game_frame(b,audio);frames++;if(no_hash)return;for(int i=0;i<160*144;i++)video=(video^game_rgb[i])*16777619u;for(int i=0;i<AUDIO_FRAMES_MAX*2;i++)sound=(sound^(uint16_t)audio[i])*16777619u;}
static void wait(unsigned n,uint8_t b){while(n--)step(b);}
static void press(uint8_t b){wait(3,b);wait(5,0);}
static uint8_t save[GAME_SAVE_SIZE],fixture[GAME_SAVE_SIZE];
static void report(const char *kind,int id){printf("%s %d frames=%lu level=%02x video=%08x audio=%08x\n",kind,id,frames,game_test_peek(0xffb4),video,sound);fflush(stdout);}
int main(int argc,char **argv){
 no_hash=getenv("NO_HASH")!=0;
 int variant=argc>1?atoi(argv[1]):0;clock_t start=clock();
 if(!game_start())return 1;game_set_light_mode(false);wait(100,0);
#ifdef SML_MONO
 press(PAD_START);wait(140,0);
 for(unsigned i=0;i<6000;i++)step(PAD_RIGHT|PAD_B|(i%((variant?59:43))<17?PAD_A:0));report("mono",variant);
#else
 /* Exercise the actual option input and verify it changes the cart flags. */
 press(PAD_SELECT);press(PAD_START);wait(70,0);game_export_save(save);if(save[0x400]!=0xff){fprintf(stderr,"options failed to open: %02x\n",save[0x400]);return 2;}
 press(PAD_B);press(PAD_SELECT);press(PAD_B);press(PAD_SELECT);press(PAD_B);wait(10,0);game_export_save(save);
 if(save[0x401]!=1||save[0x402]!=1||save[0x403]!=1){fprintf(stderr,"options failed to toggle: %02x %02x %02x\n",save[0x401],save[0x402],save[0x403]);return 3;}
 press(PAD_START);wait(20,0);game_export_save(save);if(save[0x400])return 4;report("options",variant);
 memcpy(fixture,save,sizeof fixture);fixture[0x40d]=2;
 for(unsigned level=0;level<12;level++){
  if(argc>2 && level!=(unsigned)atoi(argv[2]))continue;
  fixture[0x401]=(level+variant)&1;fixture[0x402]=((level+variant)>>1)&1;fixture[0x403]=((level+variant)>>2)&1;
  game_import_save(fixture);if(!game_start())return 5;wait(105,0);
  for(unsigned j=0;j<level;j++)press(PAD_B);
  unsigned expected=(level/3+1)*16+level%3+1;unsigned actual=game_test_peek(0xffb4);
  fprintf(stderr,"TEST LEVEL %02x\n",expected);
  if(actual!=expected){fprintf(stderr,"level select %u expected %02x actual %02x\n",level,expected,actual);return 6;}
  press(PAD_START);wait(120,0);
  for(unsigned f=0;f<(argc>3?(unsigned)atoi(argv[3]):650);f++)step(PAD_RIGHT|PAD_B|(f%(variant?53:43)<(variant?23:17)?PAD_A:0));
  report("level",expected);
 }
#endif
 fprintf(stderr,"CPU %.3fs frames=%lu\n",(double)(clock()-start)/CLOCKS_PER_SEC,frames);
 const char *dump=getenv("SML_SAVE_DUMP");
 if(dump){game_export_save(save);FILE *f=fopen(dump,"wb");if(!f)return 7;bool ok=fwrite(save,1,sizeof save,f)==sizeof save;if(fclose(f)||!ok)return 7;}
#ifdef GB_AOT_COUNT
 fprintf(stderr,"AOT native instructions=%llu fallback entries=%llu\n",gb_aot_hits,gb_aot_misses);
#endif
 return 0;}
