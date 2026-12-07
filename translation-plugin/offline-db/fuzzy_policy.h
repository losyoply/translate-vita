#ifndef VTO_FUZZY_POLICY_H
#define VTO_FUZZY_POLICY_H
/* Existing VTP2 values 0/1 remain readable; 1 means the default threshold. */
#define VTO_FUZZY_DEFAULT 85u
static inline int vto_fuzzy_setting_valid(unsigned v){return v<=1||(v>=50&&v<=100);}
static inline unsigned vto_fuzzy_threshold(unsigned v){return v==1?VTO_FUZZY_DEFAULT:v;}
/* First enable uses the default; step through percentages or off. */
static inline unsigned vto_fuzzy_step(unsigned value,int delta){
    unsigned v=vto_fuzzy_threshold(value);
    if(!v)return delta<0?100:VTO_FUZZY_DEFAULT;
    if(delta<0)return v<=50?0:v-5<50?50:v-5;
    return v>=100?0:v+5>100?100:v+5;
}
#endif
