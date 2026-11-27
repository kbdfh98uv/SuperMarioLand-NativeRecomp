#include "../recomp/pacing.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

int main(void) {
    const int64_t frequency=10000000, epoch=10000000, native=(frequency*70224+2097152)/4194304;
    const int64_t refreshes[]={166667,166833,83333,83417,69444,133333,0};
    for(unsigned i=0;i<sizeof(refreshes)/sizeof(refreshes[0]);i++){
        int64_t r=refreshes[i];
        FrameClock c={.frequency=frequency};
        configure_clock(&c,epoch,r,epoch-250,true);
        bool synced=i<4;
        assert(c.refresh==(synced?r:0));
        assert(c.period==(synced ? r*(i<2?1:2) : native));
        assert(c.deadline>=epoch && c.deadline<=epoch+(r?r:1));
        for(unsigned j=1;j<5000;j++){
            int64_t prev=c.deadline;
            int64_t jitter=(j*137)%1100;
            if(j%181==0) jitter+=c.period*11/4;
            if(j==1700) jitter+=frequency*3;
            int64_t start=prev+jitter;
            int64_t work=j%211==0?2*c.period:500;
            advance_clock(&c,start,start+work);
            assert(c.deadline>start+work-1 && c.deadline>=start+c.period/2);
            assert((c.deadline-prev)%c.period==0);
        }
        printf("refresh_ticks=%" PRId64 " period=%" PRId64 " 4999 deadlines passed\n",r,c.period);
    }
    return 0;
}
