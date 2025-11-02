#include "util.h"
#include "timer.h"
#include "macro.h"

// 比较器
bool Timer::Comparator::operator()(const Timer::ptr& lhs, const Timer::ptr& rhs) const{
    // 降序
    if(!lhs && !rhs){
        return false;
    }
    if(!lhs){
        return true;
    }
    if(!rhs){
        return false;
    }
    if(lhs->m_next < rhs->m_next){
        return true;
    }
    if(lhs->m_next > rhs->m_next){
        return false;
    }
    return lhs.get() < rhs.get();
}

Timer::Timer(uint64_t ms, std::function<void()> cb, bool recurring, TimerManager* manager)
    : m_recurring(recurring)
    , m_ms(ms)
    , m_cb(cb)
    , m_manager(manager){
    m_next = m_ms + GetElapsedMS();
}

Timer::Timer(uint64_t next)
    : m_next(next){
}

bool Timer::cancel(){
    TimerManager::RWMutexType::WriteLock lock(m_manager->m_mutex);
    if(m_cb){
        m_cb = nullptr;
        // 查找自己删除
        auto it = m_manager->m_timers.find(shared_from_this());
        // ? 如果不存在于 timers 中
        m_manager->m_timers.erase(it);
        return true;
    }
    return false;
}

bool Timer::refresh(){
    TimerManager::RWMutexType::WriteLock lock(m_manager->m_mutex);
    if(!m_cb){
        return false;
    }
    auto it = m_manager->m_timers.find(shared_from_this());
    if(it == m_manager->m_timers.end()){
        return false;
    }
    m_manager->m_timers.erase(it);
    m_next = GetElapsedMS() + m_ms;
    m_manager->m_timers.insert(shared_from_this());
    return true;
}

bool Timer::reset(uint64_t ms, bool from_now){
    if(ms == m_ms && !from_now){
        // 跟原来设置时间一致
        return true;
    }
    TimerManager::RWMutexType::WriteLock lock(m_manager->m_mutex);
    if(!m_cb){
        return false;
    }
    auto it = m_manager->m_timers.find(shared_from_this());
    if(it == m_manager->m_timers.end()){
        return false;
    }
    // 删除任务
    m_manager->m_timers.erase(it);
    uint64_t start = 0;
    if(from_now){
        start = GetElapsedMS();
    }else{
        // 之前的时间开始，只不过是重新设置定时时间触发
        start = m_next - m_ms;
    }
    m_ms = ms;
    m_next = start + m_ms;
    // 因为修改了时间，需要检查是否要调整最小堆
    m_manager->addTimer(shared_from_this(), lock);
    return true;
}

TimerManager::TimerManager() {
    m_previouseTime = GetElapsedMS();
}

TimerManager::~TimerManager() {
}

Timer::ptr TimerManager::addTimer(uint64_t ms, std::function<void()> cb, bool recurring){
    Timer::ptr timer(new Timer(ms, cb, recurring, this));
    RWMutexType::WriteLock lock(m_mutex);
    addTimer(timer, lock);
    return timer;
}

static void OnTimer(std::weak_ptr<void> weak_cond, std::function<void()> cb){
    // 仅在关联的 ​​条件对象​​（通过 weak_cond 指定）未被销毁时触发回调
    std::shared_ptr<void> tmp = weak_cond.lock();
    // 满足条件触发
    if(tmp){    // 条件对象仍存活
        cb();
    }
}

// 满足特定条件时触发回调
Timer::ptr TimerManager::addConditionTimer(uint64_t ms, std::function<void()> cb, std::weak_ptr<void> weak_cond, bool recurring){
    return addTimer(ms, std::bind(&OnTimer, weak_cond, cb), recurring);
}

uint64_t TimerManager::getNextTimer(){
    RWMutexType::ReadLock lock(m_mutex);
    m_tickled = false; // 确保最近时间已经更新
    if(m_timers.empty()){
        // 64位无符号全1（0xFFFFFFFFFFFFFFFF）-- 表示没有定时器
        return ~0ull;
    }

    const Timer::ptr& next = *m_timers.begin();
    uint64_t now_ms = GetElapsedMS();
    if(now_ms >= next->m_next){
        return 0;
    } else {
        return next->m_next - now_ms;
    }
}

void TimerManager::listExpiredCb(std::vector<std::function<void()>>& cbs){
    uint64_t now_ms = GetElapsedMS();
    std::vector<Timer::ptr> expired;
    {
        RWMutexType::ReadLock lock(m_mutex);
        if(m_timers.empty()){
            return;
        }
    }
    // 双重锁：防止在释放读锁后、加写锁前其他线程清空了定时器。
    RWMutexType::WriteLock lock(m_mutex);
    if(m_timers.empty()) {
        return;
    }
    // 处理系统时间回退
    bool rollover = false;
    if(SYLAR_UNLIKELY(detectClockRollover(now_ms))){
        // 使用clock_gettime(CLOCK_MONOTONIC_RAW)，应该不可能出现时间回退的问题
        // 时间回退了
        rollover = true;
    }
    if(!rollover && ((*m_timers.begin())->m_next > now_ms)){
        // 最早定时器未到期，直接返回
        return ;
    }

    Timer::ptr now_timer(new Timer(now_ms));
    // 正常情况： 找到第一个 m_next ≥ now_ms 的定时器，其前面的所有定时器均到期。
    // 若时间回退（rollover=true），则强制处理所有定时器（it = m_timers.end()）。
    // lower_bound 指向第一个 >= now_timer 的定时器（未到期的第一个定时器）
    auto it = rollover ? m_timers.end() : m_timers.lower_bound(now_timer);
    while(it != m_timers.end() && (*it)->m_next == now_ms){
        ++it;   // 确保 it 最终指向第一个 ​​未到期​​ 的定时器
    }
    // 在 expired.begin() 中插入开头到当前等于now_ms的定时器  存放已到期定时器
    expired.insert(expired.begin(), m_timers.begin(), it);      
    m_timers.erase(m_timers.begin(), it);
    cbs.reserve(expired.size());
    
    for(auto& timer : expired){

        cbs.push_back(timer->m_cb);
        if(timer->m_recurring){
            // 需要循环
            timer->m_next = timer->m_ms + now_ms;
            m_timers.insert(timer);
        } else {
            timer->m_cb = nullptr;
        }
    }
}

void TimerManager::addTimer(Timer::ptr val, RWMutexType::WriteLock& lock){
    auto it = m_timers.insert(val).first;
    // 检查是否插入到集合前端且需触发回调​
    bool at_front = (it == m_timers.begin()) && !m_tickled;
    // !m_tickled 当前没有其他线程正在处理“前端插入”事件（避免重复触发）
    if(at_front){
        m_tickled = true;
    }
    lock.unlock();
    
    if(at_front){
        // 用于通知外部（如事件循环）​​“最早到期定时器已更新”​​。 需要重新计算等待时间。
        onTimerInsertedAtFront();
    }
}

bool TimerManager::detectClockRollover(uint64_t now_ms){
    bool rollover = false;
    if(now_ms < m_previouseTime
        && now_ms < (m_previouseTime - 60 * 60 * 1000)){
        rollover = true;
    }
    m_previouseTime = now_ms;
    return rollover;
}

bool TimerManager::hasTimer() {
    RWMutexType::ReadLock lock(m_mutex);
    return !m_timers.empty();
}