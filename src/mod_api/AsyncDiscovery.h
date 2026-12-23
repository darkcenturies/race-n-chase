#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
namespace re3platform {
/* A worker owns its inputs/result independently of the engine. Closing the
 * owner never waits for a stalled OS enumerator; a late result is discarded.
 * Only Take runs on the engine thread. No engine callback or object is captured. */
template<class Result> class AsyncDiscovery {
    struct State {std::atomic<bool> closed{false},ready{false};std::mutex mutex;std::optional<Result> result;};
    std::shared_ptr<State> state;
public:
    ~AsyncDiscovery(){Close();}
    template<class Discover> bool Start(Discover discover){
        if(state)return false;
        try{
            auto pending=std::make_shared<State>();state=pending;
            std::thread([pending,discover=std::move(discover)]()mutable{
                try{
                    auto result=discover();
                    if(pending->closed.load(std::memory_order_acquire))return;
                    {std::lock_guard<std::mutex> guard(pending->mutex);pending->result=std::move(result);}
                }catch(...){}
                pending->ready.store(true,std::memory_order_release);
            }).detach();return true;
        }catch(...){Close();return false;}
    }
    bool Take(Result& result){
        auto pending=state;if(!pending || !pending->ready.load(std::memory_order_acquire))return false;
        {std::lock_guard<std::mutex> guard(pending->mutex);if(pending->result)result=std::move(*pending->result);}
        Close();return true;
    }
    void Close(){if(state){state->closed.store(true,std::memory_order_release);state.reset();}}
};
}
