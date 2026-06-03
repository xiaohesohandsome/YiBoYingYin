#ifndef CONDMUTEX_H
#define CONDMUTEX_H

#include "SDL.h"

/**
 * @brief 基于SDL的互斥锁和条件变量封装类
 *
 * 提供线程同步的基本操作：加锁、解锁、等待、唤醒。
 * 用于保护共享资源（如音视频包列表）的并发访问。
 */
class CondMutex {
public:
    CondMutex();
    ~CondMutex();

    void lock();       // 加锁
    void unlock();     // 解锁
    void signal();     // 唤醒一个等待线程
    void broadcast();  // 唤醒所有等待线程
    void wait();       // 等待条件变量（自动解锁并阻塞）

private:
    /** 互斥锁指针 */
    SDL_mutex *_mutex = nullptr;
    /** 条件变量指针 */
    SDL_cond *_cond = nullptr;
};

#endif // CONDMUTEX_H
