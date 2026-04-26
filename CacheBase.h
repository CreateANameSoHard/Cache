#pragma once

template<class Key, class Value>
class CacheBase
{
    public:
        virtual ~CacheBase()= default;
        virtual void put(Key, Value) = 0;
        virtual Value get(Key) = 0;
        virtual bool get(Key, Value&) = 0; //return value by ref
};