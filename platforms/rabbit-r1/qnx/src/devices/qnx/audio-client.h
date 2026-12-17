#pragma once
#include "audio/endpoint.h"
class MarathonAudio {
    audio_endpoint *endpoint = nullptr;
public:
    MarathonAudio() = default;
    MarathonAudio(const MarathonAudio &) = delete;
    MarathonAudio &operator=(const MarathonAudio &) = delete;
    ~MarathonAudio() {
        if(endpoint){
            audio_send(endpoint,R1_QUIET,0,audio_ms());
            munmap(endpoint,sizeof(*endpoint));
        }
    }
    unsigned status(){
        if(!endpoint) endpoint=audio_open(0);
        const unsigned state=audio_status(endpoint,audio_ms());
        if(endpoint && !state){
            munmap(endpoint,sizeof(*endpoint));
            endpoint=nullptr;
        }
        return state;
    }
    bool send(unsigned kind,unsigned volume){
        if(kind && !status()) return false;
        return audio_send(endpoint,kind,volume,audio_ms());
    }
};
