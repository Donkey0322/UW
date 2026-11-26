#pragma once
#include <cstring>
#include <MemHierarchy.h>
#include "Sort.h"

// Borrow CLI argv until apply() copies configuration to the plan. No global
// mutable options and no tier-only heap for an off/default invocation.
struct StorageTierOptions
{
    bool enabled,seen[5];
    char const *ssd,*hdd;
    uint64_t ssdLimit,hddLimit;
    StorageTierOptions() : enabled(false),seen{false,false,false,false,false},
        ssd(NULL),hdd(NULL),ssdLimit(SSD_SIZE),hddLimit(HDD_SIZE) {}
    static bool number(char const *p,uint64_t &n) {
        if(!p || !*p) return false;
        n=0;
        for(;*p;++p) { if(*p<'0'||*p>'9') return false; unsigned d=*p-'0';
            if(n>(UINT64_MAX-d)/10) return false; n=n*10+d; }
        return true;
    }
    // index is 0:on/off, 1:SSD root, 2:HDD root, 3:SSD bytes, 4:HDD bytes.
    bool set(int index,char const *value) {
        if(index<0 || index>4 || seen[index] || !value || !*value) return false;
        seen[index]=true;
        if(index==0) { if(!strcmp(value,"on")) enabled=true; else if(!strcmp(value,"off")) enabled=false; else return false; }
        else if(index==1) ssd=value;
        else if(index==2) hdd=value;
        else if(!number(value,index==3?ssdLimit:hddLimit)) return false;
        return true;
    }
    void apply(SortPlan *plan) const {
        if(enabled && (!ssd || !hdd)) throw PlanError("storage tiers require both roots");
        if((ssd!=NULL)!=(hdd!=NULL)) throw PlanError("storage tiers require both roots");
        if(ssd) plan->setStorageTierDirectories(ssd,hdd);
        if(seen[3] || seen[4]) plan->setStorageTierLimits(ssdLimit,hddLimit);
        plan->setStorageTiersEnabled(enabled);
    }
    // Token syntax used by external_driver: key=value (spaces stay in argv).
    int token(char const *arg) {
        char const *names[]={"storage-tiers=","ssd-dir=","hdd-dir=","ssd-limit=","hdd-limit="};
        for(int i=0;i<5;++i) if(!strncmp(arg,names[i],strlen(names[i]))) return set(i,arg+strlen(names[i]))?1:-1;
        return 0;
    }
};
