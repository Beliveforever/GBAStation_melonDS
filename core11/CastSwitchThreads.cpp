#include "CastSwitchThreads.h"
#include <cerrno>
#include <memory>
#include <new>
#include <pthread.h>

namespace {
thread_local bool castingThread=false;
struct Launch {
    void* (*entry)(void*);
    void* argument;
};
void* enter(void* argument) {
    auto launch=std::unique_ptr<Launch>(static_cast<Launch*>(argument));
    const auto task=*launch;
    launch.reset();
    Core11::Cast::SwitchThreadScope scope;
    return task.entry(task.argument);
}
}

Core11::Cast::SwitchThreadScope::SwitchThreadScope():previous(castingThread) { castingThread=true; }
Core11::Cast::SwitchThreadScope::~SwitchThreadScope() { castingThread=previous; }

extern "C" int __real_pthread_create(pthread_t*,const pthread_attr_t*,void*(*)(void*),void*);
extern "C" int __wrap_pthread_create(pthread_t* thread,const pthread_attr_t* attributes,
                                      void*(*entry)(void*),void* argument) {
    if (!castingThread || attributes) return __real_pthread_create(thread,attributes,entry,argument);
    auto* launch=new(std::nothrow) Launch{entry,argument};
    if (!launch) return EAGAIN;
    pthread_attr_t stack;
    int result=pthread_attr_init(&stack);
    if (!result) {
        result=pthread_attr_setstacksize(&stack,256*1024);
        if (!result) result=__real_pthread_create(thread,&stack,enter,launch);
        pthread_attr_destroy(&stack);
    }
    if (result) delete launch;
    return result;
}
