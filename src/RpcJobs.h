#ifndef OPENRPC_JOBS_H
#define OPENRPC_JOBS_H
#include "RpcCore.h"
#include <new>
namespace OpenRpc {
template<class T, class Platform, unsigned Capacity = MaxPending> class JobStore {
    PendingTable<T, Capacity> pending_;
    struct Guard {
        Guard() { Platform::Lock(); }
        ~Guard() { Platform::Unlock(); }
    };
public:
    JobStore() {}
    T* Create() { return new(std::nothrow) T; }
    void Add(T* p) { Platform::Increment(&p->references); }
    void Release(T* p) {
        if (p && Platform::Decrement(&p->references) == 0) delete p;
    }
    U32 Publish(T* p, U32 now) {
        Guard guard;
        U32 token = pending_.Insert(p);
        if (!token) { Evict(now); token = pending_.Insert(p); }
        if (token) { p->token = token; p->started = now; Add(p); }
        return token;
    }
    // Any connection may collect a result, as in JRPC2.
    T* Poll(U32 token, bool& completed) {
        Guard guard;
        T* p = pending_.Find(token); completed = false;
        if (!p) return 0;
        completed = Platform::Read(&p->done) != 0;
        if (completed) pending_.Remove(token);
        else Add(p);
        return p;
    }
    void Cancel(U32 token) {
        T* p;
        { Guard guard; p = pending_.Remove(token); }
        Release(p);
    }
    void Complete(T* p, U32 now) { p->finished = now; Platform::Exchange(&p->done, 1); }
    void Reap(U32 now, U32 ttl) {
        Guard guard;
        for (unsigned i = 0; i < Capacity; ++i) {
            T* p = pending_.At(i);
            if (p && Platform::Read(&p->done) && U32(now - p->finished) >= ttl) Release(pending_.Remove(pending_.TokenAt(i)));
        }
    }
private:
    // Makes room by dropping the oldest result nobody collected. Failing that,
    // the oldest call, if it has run for a minute: it was most likely cut off
    // when its title ended, and frees itself if it does return.
    void Evict(U32 now) {
        U32 oldest = 0; bool done = false;
        for (unsigned i = 0; i < Capacity; ++i) {
            T* p = pending_.At(i); U32 token = pending_.TokenAt(i);
            if (!p) continue;
            bool finished = Platform::Read(&p->done) != 0;
            if (!finished && U32(now - p->started) < 60000) continue;
            if (!oldest || finished > done || (finished == done && token < oldest)) { oldest = token; done = finished; }
        }
        if (oldest) Release(pending_.Remove(oldest));
    }
    JobStore(const JobStore&);
    JobStore& operator=(const JobStore&);
};
}
#endif
