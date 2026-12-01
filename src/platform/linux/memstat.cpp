#include "platform/memstat.h"
#include <cstdio>
#include <cstring>
namespace memstat {
namespace {
void read(unsigned long *virt,unsigned long *resident,unsigned long *data)
{
    *virt=*resident=*data=0;
    FILE *file=fopen("/proc/self/status","r");if(!file)return;
    char line[256];unsigned long value;
    while(fgets(line,sizeof(line),file)) {
        if(sscanf(line,"VmSize: %lu",&value)==1)*virt=value/1024;
        if(sscanf(line,"VmRSS: %lu",&value)==1)*resident=value/1024;
        if(sscanf(line,"VmData: %lu",&value)==1)*data=value/1024;
    }
    fclose(file);
}
}
uint32_t virtual_mb(){unsigned long v,r,d;read(&v,&r,&d);return (uint32_t)v;}
void line(char *out,size_t n,bool){unsigned long v,r,d;read(&v,&r,&d);snprintf(out,n,"virtual %lu MB, data %lu MB, resident %lu MB",v,d,r);}
}
