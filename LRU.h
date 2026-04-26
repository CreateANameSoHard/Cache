#pragma once
#include <memory>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <vector>
#include <cmath>
#include <cstring>

#include "CacheBase.h"

template <class Key, class Value>
class LRUCache;
//链表节点
template <class Key, class Value>
class Node
{
public:
    Node(Key key, Value value)
        : key_(key),
          value_(value),
          pre_(nullptr),
          next_(nullptr)
    {
    }

    Key getKey() const { return key_; }
    Value getValue() const { return value_; }
    void setValue(const Value &v) { value_ = v; }

private:
    Key key_;
    Value value_;
    std::weak_ptr<Node> pre_; //注意这里要用弱引用指针 否则会循环引用
    std::shared_ptr<Node> next_;

    friend class LRUCache<Key, Value>;
};

template <class Key, class Value>
class LRUCache : public CacheBase
{
public:
    using NodePtr = std::shared_ptr<Node>;
    using NodeMap = std::unordered_map<Key, NodePtr>;
    LRUCache(size_t capacity)
        : capacity_(capacity)
    {
        if (!capacity_)
            capacity_ = 1;
        head_ = std::make_shared<Node<Key, Value>>(Key(), Value());
        tail_ = std::make_shared<Node<Key, Value>>(Key(), Value());
        head_->next_ = tail_;
        tail_->pre_ = head_;
    }

    ~LRUCache() override = default;

    Value get(Key key) override
    {
        Value value{};
        get(key, value);
        return value;
    }
    bool get(Key key, Value &value) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = nodeMap_.find(key);
        if (it != nodeMap_.end())
        {
            value = it->second->getValue();
            updateNodePos(it->second);
            return true;
        }
        return false;
    }

    void put(Key key, const Value &value) override
    {
        if (capacity_ <= 0)
            return;

        std::lock_guard<std::mutex> lock(mutex_);
        auto it = nodeMap_.find(key);
        if (it != nodeMap_.end())
        {
            updateNodeValue(key, value);
        }
        else
        {
            addNode(key, value);
        }
    }

    void erase(Key key)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = nodeMap_.find(key);
        if (it != nodeMap_.end())
        {
            Remove(it->second);
            nodeMap_.erase(it);
        }
    }

private:
    // 添加到链表、map里
    void addNode(Key key, Value value)
    {
        if (nodeMap_.size() >= capacity_)
        {
            evictOldest();
        }
        auto node = std::make_shared<Node>(key, value);
        Insert(node);
        nodeMap_[key] = node;
    }

    // 尾插
    void Insert(NodePtr node)
    {
        if (!node)
            return;
        node->next_ = tail_;
        node->pre_ = tail_->pre_.lock();

        tail_->pre_.lock()->next_ = node;
        tail_->pre_ = node;
    }
    // 从链表里删除
    void Remove(NodePtr node)
    {
        if (!node || node->pre_.expired() || !node->next_)
            return;
        auto next = node->next_;
        auto pre = node->pre_.lock();

        pre->next_ = next;
        next->pre_ = pre;
        node->next_ = nullptr;
        node->pre_.reset();
    }
    // 删掉过期节点
    void evictOldest()
    {
        auto firstNode = head_->next_;
        Remove(firstNode);
        nodeMap_.erase(firstNode->getKey());
    }
    // 更新节点位置
    void updateNodePos(NodePtr node)
    {
        Remove(node);
        Insert(node);
    }
    // 更新节点值、位置 值的内存可能很大 用引用传
    void updateNodeValue(Key key, const Value &value)
    {
        auto it = nodeMap_.find(key);
        it->second->setValue(value);
        updateNodePos(it->second);
    }

    size_t capacity_;
    NodeMap nodeMap_;
    std::mutex mutex_;

    NodePtr head_;
    NodePtr tail_;
};


template <class Key, class Value>
class HashLRUCache : public CacheBase
{
public:
    HashLRUCache(size_t capacity, int sliceNum)
        : capacity_(capacity),
          sliceNum_(sliceNum > 0 ? sliceNum : 4)
    {
        lruCaches_.reserve(sliceNum_);
        int partition = std::ceil(static_cast<double>(capacity_) / sliceNum_);
        for (int i = 0; i < sliceNum_; i++)
        {
            lruCaches_.emplace_back(std::unique_ptr<LRUCache<Key, Value>(new LRUCache<Key, Value>(partition))>);
        }
    }

    ~HashLRUCache() override = default;

    Value get(Key key)
    {
        Value value;
        get(key, value);
        return value;
    }
    bool get(Key key, Value &value)
    {
        size_t idx = hash(key) % sliceNum_;
        return lruCaches_[idx]->get(key, value);
    }
    void put(Key key, Value value)
    {
        size_t idx = hash(key) % sliceNum_;
        lruCaches_[idx]->put(key, value);
    }

private:
    size_t hash(Key key)
    {
        std::hash<Key> hashFunc;
        return hashFunc(key);
    }

    size_t capacity_;
    int sliceNum_;
    std::vector<std::unique_ptr<LRUCache<Key, Value>>> lruCaches_;
};