
#pragma once
#include <cstddef>
#include <cstdint>
#include <new>
#include <stdexcept>
#include <type_traits>
#include "logger.hpp"
#include "util.hpp"

inline static Logger logger;

template <typename T>
class ObjectPool {
public:
    struct Block {
        Block* next = nullptr;
        size_t usedSlots = 0;
        size_t totalSlots = 0;
        T* slots = nullptr;
    };

    struct FreeNode {
        FreeNode* next;
    };

    Block* _blockHead = nullptr;
    FreeNode* _freeHead = nullptr;
    size_t _currentBlockCapacity = (1U << 20);
    static constexpr size_t MAX_BLOCK_CAPACITY = (1U << 30);
    static constexpr size_t BLOCK_ALIGNMENT = 64;

    ~ObjectPool() {
        while(_blockHead != nullptr) {
            auto* toDelete = _blockHead;
            _blockHead = _blockHead->next;
            ::operator delete(toDelete, std::align_val_t(BLOCK_ALIGNMENT));
        }
    }

    [[nodiscard]] static ObjectPool& instance() {
        thread_local ObjectPool objectPool{};
        return objectPool;
    }

    T* allocate_slot() {
        T* newSlot = nullptr;
        if (_freeHead != nullptr) [[likely]] {
            newSlot = reinterpret_cast<T*>(_freeHead);
            _freeHead = _freeHead->next;
        } else {
            if(_blockHead->usedSlots == _blockHead->totalSlots) {
                add_block();
            }
            newSlot = &_blockHead->slots[_blockHead->usedSlots];
            ++_blockHead->usedSlots;
        } 
        return newSlot;
    }

    void deallocate_slot(T* slot) {
        if(slot == nullptr) [[unlikely]] return;
        auto* newFreeNode = reinterpret_cast<FreeNode*>(slot);
        newFreeNode->next = _freeHead;
        _freeHead = newFreeNode;
    }

private:
    ObjectPool(size_t startingBlockCapacity = (1U << 20)) : _currentBlockCapacity(startingBlockCapacity) {
        add_block();
    }
    // marking copy/move constructors and copy/move assignment operators as deleted as singleton
    ObjectPool(const ObjectPool& other) = delete;
    ObjectPool(ObjectPool&&) = delete;
    ObjectPool& operator=(const ObjectPool& other) = delete;
    ObjectPool& operator=(ObjectPool&& other) = delete;
    void add_block() {
       const size_t blockSize = sizeof(Block) + alignof(T) - 1 + sizeof(T) * _currentBlockCapacity;
       auto* rawBytes = ::operator new(blockSize, std::align_val_t(BLOCK_ALIGNMENT));
       Block* block = new (rawBytes) Block{.next = _blockHead, .totalSlots = _currentBlockCapacity};
       block->slots = reinterpret_cast<T*>(hft::align_up(reinterpret_cast<uintptr_t>(rawBytes) + sizeof(Block), alignof(T)));
       _blockHead = block;  
       _currentBlockCapacity = std::min(MAX_BLOCK_CAPACITY, _currentBlockCapacity<<1);
    }
};

template <typename T>
class PoolAllocator {
public:
    using value_type = T;
    using is_always_equal = std::true_type;
    PoolAllocator() noexcept = default;
    ~PoolAllocator() = default;
    T* allocate(size_t n) {
        if(n == 1) [[likely]] {
            return ObjectPool<T>::instance().allocate_slot();
        } else if(n == 0) {
            return nullptr;
        } else {
            throw std::logic_error("Cannot allocate more than one object from the object pool");
        }
    }
    void deallocate(T* p, size_t n) {
        if(p != nullptr) {
            if(n == 1) [[likely]] {
                ObjectPool<T>::instance().deallocate_slot(p);
            } else if(n == 0) {
                return;
            } else {
                throw std::logic_error("Cannot deallocate more than one object from the object pool");
            }
        } else {
            return;
        }
    }
    bool operator==(const PoolAllocator<T> other) const noexcept { return true; }
    bool operator!=(const PoolAllocator<T> other) const noexcept { return false; }
};