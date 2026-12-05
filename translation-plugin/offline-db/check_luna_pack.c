/* Local validation tool. Accepts source and NEW output path; never embeds
 * or distributes the user's translation pack. */
#include "index.h"
#include <stdio.h>
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"usage: check_luna_pack SOURCE NEW_INDEX TITLE_ID\n");return 2;}
    VtoIndex x={0};int rc=vto_create(&x,argv[2],argv[3]);
    if(rc!=VTO_EXACT){fprintf(stderr,"create=%d\n",rc);return 1;}
    rc=vto_import_luna(&x,argv[1]);
    if(rc==VTO_EXACT)rc=vto_finish(&x);
    printf("import=%d rows=%u\n",rc,x.rows);vto_close(&x);
    return rc==VTO_EXACT?0:1;
}
