#include <assert.h>
#include <stdio.h>
#include "options.h"
int main(void){
 uint8_t p[8]; GameOptions in={960,864,true,false,true},out={320,288,false,false,false};
 options_encode(p,in);assert(options_decode(&out,p,8));
 assert(out.width==960&&out.height==864&&out.muted&&!out.light&&out.stretch);
 p[2]=2;assert(!options_decode(&out,p,8)&&out.width==960);p[2]=1;
 assert(!options_decode(&out,p,7));p[3]=128;assert(!options_decode(&out,p,8));
 options_encode(p,(GameOptions){1,9000,false,true,false});
 assert(options_decode(&out,p,8)&&out.width==160&&out.height==4096&&out.light);
 assert(pad_from_joystick(32768,32768,0,65535)==0);
 assert(pad_from_joystick(0,65535,3,65535)==(PAD_LEFT|PAD_DOWN|PAD_A|PAD_B));
 assert(pad_from_joystick(65535,0,12,65535)==(PAD_RIGHT|PAD_UP|PAD_SELECT|PAD_START));
 assert(pad_from_joystick(0,65535,0,4500)==(PAD_UP|PAD_RIGHT));
 assert(pad_from_joystick(0,0,0,18000)==PAD_DOWN);
 puts("Preferences and gamepad mapping: OK");
}
