#pragma once
#include <list>
#include <unordered_map>

template <typename Key, typename Value>
class LRUCache {
public:
    explicit LRUCache(size_t capacity) : capacity_(capacity) {}

    bool get(const Key& key, Value& value) {
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        // 移动到头部
        items_.splice(items_.begin(), items_, it->second);
        value = it->second->second;
        return true;
    }

    void put(const Key& key, const Value& value) {
        auto it = map_.find(key);
        if (it != map_.end()) {
            // 更新值并移动到头部
            it->second->second = value;
            items_.splice(items_.begin(), items_, it->second);
            return;
        }
        // 插入新节点
        if (items_.size() >= capacity_) {
            // 淘汰末尾
            auto last = items_.back().first;
            map_.erase(last);
            items_.pop_back();
        }
        items_.emplace_front(key, value);
        map_[key] = items_.begin();
    }

private:
    size_t capacity_;
    std::list<std::pair<Key, Value>> items_; 
    std::unordered_map<Key, typename decltype(items_)::iterator> map_; //直接映射list的迭代器
};