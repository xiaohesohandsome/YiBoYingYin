#include "condmutex.h"

/**
 * @brief 构造函数：创建SDL互斥锁和条件变量
 */
CondMutex::CondMutex() {
    // 创建互斥锁
    _mutex = SDL_CreateMutex();
    // 创建条件变量
    _cond = SDL_CreateCond();
}

/**
 * @brief 析构函数：销毁SDL互斥锁和条件变量
 */
CondMutex::~CondMutex() {
    SDL_DestroyMutex(_mutex);
    SDL_DestroyCond(_cond);
}

/**
 * @brief 加锁
 */
void CondMutex::lock() {
    SDL_LockMutex(_mutex);
}

/**
 * @brief 解锁
 */
void CondMutex::unlock() {
    SDL_UnlockMutex(_mutex);
}

/**
 * @brief 唤醒一个等待该条件变量的线程
 */
void CondMutex::signal() {
    SDL_CondSignal(_cond);
}

/**
 * @brief 唤醒所有等待该条件变量的线程
 */
void CondMutex::broadcast() {
    SDL_CondBroadcast(_cond);
}

/**
 * @brief 等待条件变量（需要先持有锁）
 */
void CondMutex::wait() {
    SDL_CondWait(_cond, _mutex);
}
