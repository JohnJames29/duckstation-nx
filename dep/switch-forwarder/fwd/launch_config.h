// SPDX-License-Identifier: MIT
// Strict shared decoder for the two-string homebrew launch record.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
static inline bool fwdParseLaunchConfig(const char* data,size_t size,char* path,size_t path_capacity,
                                      char* args,size_t args_capacity)
{
    if(!data||size<4||size>2046) return false;
    const char* first=(const char*)memchr(data,0,size);
    if(!first||first==data) return false;
    const size_t path_len=(size_t)(first-data);
    if(path_len>=path_capacity||path_len+1>=size) return false;
    const char* arg_start=first+1;
    const size_t remaining=size-path_len-1;
    const char* second=(const char*)memchr(arg_start,0,remaining);
    if(!second||second==arg_start||second!=data+size-1) return false;
    const size_t args_len=(size_t)(second-arg_start);
    if(args_len>=args_capacity) return false;
    if(path) memcpy(path,data,path_len+1);
    if(args) memcpy(args,arg_start,args_len+1);
    return true;
}
