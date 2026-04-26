#pragma once

#include <list>
#include <unordered_map>
#include <memory>
#include <cassert>
#include <algorithm>

enum class ARCType {
    T1, T2, B1, B2
};

template <class Key, class Value>
struct ARCEntry {
    Key key;
    Value value;
    ARCType type;
    typename std::list<std::shared_ptr<ARCEntry<Key, Value>>>::iterator iter; //entry所在容器的迭代器 方便快速获取位置
};

template <class Key, class Value>
class ARC {
public:
    explicit ARC(int capacity)
        : capacity_(capacity)
        , p_(0.0)
    {
        list_table_[ARCType::T1] = &T1_;
        list_table_[ARCType::T2] = &T2_;
        list_table_[ARCType::B1] = &B1_;
        list_table_[ARCType::B2] = &B2_;
    }

    // 获取缓存项。如果 key 在 T1/T2 中，返回 true 并填充 value；
    // 如果在 B1/B2 中，会调整 p 并替换，但值已丢失，返回 false（需要外部重新 put）；
    // 完全未命中则返回 false。
    bool get(const Key& key, Value& value) {
        if (capacity_ <= 0) return false;

        auto it = key_table_.find(key);
        if (it == key_table_.end()) {
            return false;               // 完全未命中
        }

        auto entry = it->second;
        ARCType type = entry->type;

        // case 1: 在 T1 或 T2 中命中 → 提升到 T2 并返回值
        if (type == ARCType::T1 || type == ARCType::T2) {
            move_to_head(entry, ARCType::T2);
            value = entry->value;
            return true;
        }

        // case 2: 在 B1 中命中 → T1 太小，增加 p，替换，移到 T2
        if (type == ARCType::B1) {
            double delta = (B1_.size() >= B2_.size()) ? 1.0 :
                           static_cast<double>(B2_.size()) / B1_.size();
            p_ = std::min(p_ + delta, static_cast<double>(capacity_));
            replace(false);                 // false 表示不是由 B2 命中触发
            move_to_head(entry, ARCType::T2);
            // 注意：从幽灵列表晋升的节点没有有效 value，需要外部重新 put
            return false;
        }

        // case 3: 在 B2 中命中 → T2 太小，减小 p，替换，移到 T2
        if (type == ARCType::B2) {
            double delta = (B2_.size() >= B1_.size()) ? 1.0 :
                           static_cast<double>(B1_.size()) / B2_.size();
            p_ = std::max(p_ - delta, 0.0);
            replace(true);                  // true 表示由 B2 命中触发
            move_to_head(entry, ARCType::T2);
            return false;
        }

        return false;
    }

    // 插入或更新缓存项
    void put(const Key& key, const Value& value) {
        if (capacity_ <= 0) return;

        auto it = key_table_.find(key);
        if (it != key_table_.end()) {
            auto entry = it->second;
            // 已存在于 T1 或 T2 → 更新值并移到 T2
            if (entry->type == ARCType::T1 || entry->type == ARCType::T2) {
                entry->value = value;
                move_to_head(entry, ARCType::T2);
                return;
            }
            // 存在于 B1 → 增加 p，替换，移到 T2 并设置新值
            if (entry->type == ARCType::B1) {
                double delta = (B1_.size() >= B2_.size()) ? 1.0 :
                               static_cast<double>(B2_.size()) / B1_.size();
                p_ = std::min(p_ + delta, static_cast<double>(capacity_));
                replace(false);
                move_to_head(entry, ARCType::T2);
                entry->value = value;
                return;
            }
            // 存在于 B2 → 减小 p，替换，移到 T2 并设置新值
            if (entry->type == ARCType::B2) {
                double delta = (B2_.size() >= B1_.size()) ? 1.0 :
                               static_cast<double>(B1_.size()) / B2_.size();
                p_ = std::max(p_ - delta, 0.0);
                replace(true);
                move_to_head(entry, ARCType::T2);
                entry->value = value;
                return;
            }
        }

        // key 完全不存在 → 需要插入新节点
        // 1) 确保空间
        assert(T1_.size() + B1_.size() <= static_cast<size_t>(capacity_));
        if (T1_.size() + B1_.size() == static_cast<size_t>(capacity_)) {
            // T1 + B1 满了，需要淘汰一个
            if (T1_.size() < static_cast<size_t>(capacity_)) {
                // 淘汰 B1 尾部（幽灵）
                auto back = B1_.back();
                key_table_.erase(back->key);
                B1_.pop_back();
                replace(false);
            } else {
                // 淘汰 T1 尾部（真实缓存）
                auto back = T1_.back();
                key_table_.erase(back->key);
                T1_.pop_back();
            }
        } else {
            // T1 + B1 未满，但总条目数可能超过 capacity_
            size_t total = T1_.size() + T2_.size() + B1_.size() + B2_.size();
            if (total >= static_cast<size_t>(capacity_)) {
                // 如果四个列表总长达到 2*capacity_，先删除 B2 尾部最老的幽灵
                if (total == 2 * static_cast<size_t>(capacity_)) {
                    auto back = B2_.back();
                    key_table_.erase(back->key);
                    B2_.pop_back();
                }
                replace(false);
            }
        }

        // 创建新节点放入 T1 头部
        auto entry = std::make_shared<ARCEntry<Key, Value>>();
        entry->key = key;
        entry->value = value;
        entry->type = ARCType::T1;
        T1_.push_front(entry);
        entry->iter = T1_.begin();
        key_table_[key] = entry;
        assert_capacity();
    }

    void remove(const Key& key) {
        auto it = key_table_.find(key);
        if (it == key_table_.end()) return;
        auto entry = it->second;
        auto list = list_table_[entry->type];
        list->erase(entry->iter);
        key_table_.erase(it);
    }

    size_t size() const { return T1_.size() + T2_.size(); }
    int capacity() const { return capacity_; }

private:
    // 将节点移到目标链表的头部（并更新迭代器）
    void move_to_head(std::shared_ptr<ARCEntry<Key, Value>> entry, ARCType new_type) {
        auto src_list = list_table_[entry->type];
        auto dst_list = list_table_[new_type];
        src_list->erase(entry->iter);
        dst_list->push_front(entry);
        entry->iter = dst_list->begin();
        entry->type = new_type;
    }

    // 替换流程：从 T1 或 T2 尾部淘汰一个真实缓存项，放入对应的幽灵列表头部
    // in_b2: 本次替换是否由 B2 命中引起（影响 T1 淘汰条件）
    void replace(bool in_b2) {
        if (T1_.empty() && T2_.empty()) return;

        bool from_t1 = false;
        if (!T1_.empty() && (T1_.size() > static_cast<size_t>(p_) ||
                             (T1_.size() == static_cast<size_t>(p_) && in_b2))) {
            from_t1 = true;
        }

        if (from_t1) {
            auto victim = T1_.back();
            T1_.pop_back();
            victim->type = ARCType::B1;
            B1_.push_front(victim);
            victim->iter = B1_.begin();
            // 幽灵列表中的值已无效，但保留 key 用于未来命中调整 p
        } else {
            auto victim = T2_.back();
            T2_.pop_back();
            victim->type = ARCType::B2;
            B2_.push_front(victim);
            victim->iter = B2_.begin();
        }
    }

    void assert_capacity() const {
        assert(T1_.size() + T2_.size() <= static_cast<size_t>(capacity_));
        assert(T1_.size() + B1_.size() <= static_cast<size_t>(capacity_));
        assert(T2_.size() + B2_.size() <= static_cast<size_t>(capacity_));
        assert(T1_.size() + T2_.size() + B1_.size() + B2_.size() <= 2 * static_cast<size_t>(capacity_));
    }

    std::list<std::shared_ptr<ARCEntry<Key, Value>>> T1_, T2_, B1_, B2_;
    std::unordered_map<ARCType, std::list<std::shared_ptr<ARCEntry<Key, Value>>>*> list_table_;
    std::unordered_map<Key, std::shared_ptr<ARCEntry<Key, Value>>> key_table_;

    int capacity_;
    double p_;   // 自适应参数
};