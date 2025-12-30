#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <cassert>
#include <iostream>
#include <sparsehash/dense_hash_map>
#include <boost/container/flat_set.hpp>
#include "object_pool.hpp"
#include "flat_hash_map.hpp"
/*
TODO:
1. Iterator for OrderList
*/
static int totalExecuted = 0;
static int64_t totalCancelled = 0;
static int64_t totalSizeReduced = 0;
static int64_t totalLevelAdds = 0;
static int64_t totalLevelRemoves = 0;
using OrderId = int64_t;
using Price = int64_t;
using Quantity = int32_t;

enum class Side : uint8_t {
    SELL,
    BUY,
    UNKNOWN
};

struct PriceSide {
    int64_t priceSide;
    PriceSide(Price price, Side side) : priceSide((price<<1ull) | static_cast<uint8_t>(side)) {}
    Price get_price() const noexcept {
        return priceSide >> 1ull;
    }
    Side get_side() const noexcept {
        return priceSide & 1ull ? Side::BUY : Side::SELL;
    }
    bool operator<(const PriceSide& other) const noexcept {
        const auto side = get_side();
        // assert(side == other.get_side());
        return ((side == Side::BUY && get_price() > other.get_price()) || (side == Side::SELL && get_price() < other.get_price())); 
    }
    bool operator>(const PriceSide& other) const noexcept {
        const auto side = get_side();
        // assert(side == other.get_side());
        return ((side == Side::BUY && get_price() < other.get_price()) || (side == Side::SELL && get_price() > other.get_price())); 
    }
    bool operator==(const PriceSide& other) const noexcept {
        return priceSide == other.priceSide;
    }
};

class Level; 


struct alignas(64) OrderNode {

    OrderNode(OrderId id_, Price price_, Quantity qty_, Side side_): id(id_), price(price_), qty(qty_), side(side_), prev(nullptr), next(nullptr), orderLevel(nullptr) {}

    OrderNode* next = nullptr;
    OrderNode* prev = nullptr;
    Level* orderLevel = nullptr;
    OrderId id;
    Price price;
    Quantity qty;
    Side side;
};

// operator<< overloads for printing
std::ostream& operator<<(std::ostream& os, const OrderNode& ord) {
    os << "(id=" << ord.id << ",{" << ord.price << "," << ord.qty << "," << static_cast<uint8_t>(ord.side) << "})";
    return os;
}

class OrderList {
public:
    void add_order_node(OrderNode* orderNode) {
        /* FIFO order! */
        orderNode->next = nullptr;
        orderNode->prev = tail;
        if(tail) [[likely]] {
            tail->next = orderNode;
            tail = orderNode;
        } else {
            tail = orderNode;
            head = orderNode;
        }    
    }
    void remove_order_node(OrderNode* orderNode) {
        if(tail == nullptr) {
            /* ERROR */
        }
        if(orderNode->prev) [[likely]] {
            orderNode->prev->next = orderNode->next;
        }
        else {
            head = orderNode->next;
        }
        if(orderNode->next) [[likely]] {
            orderNode->next->prev = orderNode->prev;
        }
        else {
            tail = orderNode->prev;
        }
        orderNode->next = nullptr;
        orderNode->prev = nullptr;
    }
    std::string get_string() const {
        OrderNode* ptr = head;
        std::string finalStr = "";
        while(ptr != nullptr) {
            std::stringstream ss;
            ss << *ptr;
            finalStr += ss.str() + "->";
            ptr = ptr->next;
        }
        return finalStr;
    }
private:
    OrderNode* head = nullptr;
    OrderNode* tail = nullptr;
};
std::ostream& operator<<(std::ostream& os, const OrderList& ord) {
    os << ord.get_string();
    return os;
}

class alignas(32) Level {
public:
    Level(PriceSide priceSide) : _priceSide(priceSide),_totalQty(0) {
        _orderList = OrderList();
    }
    void add_order_to_level(OrderNode* orderNode) {
        _orderList.add_order_node(orderNode);
        orderNode->orderLevel = this;
        _totalQty += orderNode->qty;
    }
    void remove_order_from_level(OrderNode* orderNode) {
        _orderList.remove_order_node(orderNode);
        orderNode->orderLevel = nullptr;
        _totalQty-=orderNode->qty;
    }
    [[nodiscard]] auto get_price() const noexcept {
        return _priceSide.get_price();
    }
    [[nodiscard]] auto get_qty() const noexcept {
        return _totalQty;
    }
    [[nodiscard]] auto get_order_list() const noexcept {
        return _orderList;
    }
    [[nodiscard]] auto get_price_side() const noexcept {
        return _priceSide;
    }
    void modify_qty(Quantity oldQty, Quantity newQty) noexcept {
        _totalQty-=oldQty;
        _totalQty+=newQty;
    }
private:
    OrderList _orderList;
    PriceSide _priceSide{0,Side::BUY};
    Quantity _totalQty = 0;
};

static_assert(sizeof(Level) <= 32);


std::ostream& operator<<(std::ostream& os, const Level& lev) {
    os << "lev:[p=" << lev.get_price() << ",tq=" << lev.get_qty() << "]:" << lev.get_order_list();
    return os;
}

template<class DerivedClass>
class LevelContainer;

template<typename T>
concept IsLevelContainer =
    std::derived_from<T, LevelContainer<T>> &&
    requires(T t, PriceSide priceSide) {
        { t.get_level(priceSide) } -> std::same_as<Level*>;
        { t.get_levels() } -> std::ranges::range;
        { t.remove_level(priceSide) } -> std::same_as<void>;
        { t.get_top_level() } -> std::same_as<Level*>;
    };

template<class DerivedClass>
class LevelContainer {
    /* should have iterable type for levels for iterating, should have get_level function, should inherit from this class! */
public:
    LevelContainer() {
        static_assert(IsLevelContainer<DerivedClass>);
    }
    [[nodiscard]] Level* get_level(PriceSide priceSide) {
        return impl()->get_level(priceSide);
    }
    void remove_level(PriceSide priceSide) {
        impl()->remove_level(priceSide);
    }
    void print() {
        for(auto& level : *impl()) {
            std::stringstream ss;
            ss << level;
            std::cout << ss.str() << "\n";
        }
    }
    size_t num_levels() {
        return impl()->get_levels().size();
    }
    Level* get_top_level() {
        return impl()->get_top_level();
    }
private:
    DerivedClass* impl() {
        return static_cast<DerivedClass*>(this);
    }
};

enum class LEVEL_CONTAINER_IMPLS : uint8_t {
    STD_MAP,
    HASHMAP_WITH_SORTED_SET,
    HASHMAP_WITH_REVERSE_SORTED_SET,
    HASHMAP_WITH_REVERSE_SORTED_VECTOR,
    HASHMAP_WITH_SORTED_LIST,
    ARRAY_WITH_DPR,
    LAST_LEVEL_CONTAINER_IMPL
};

static constexpr auto currentLevelContainerImplType = LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_REVERSE_SORTED_VECTOR;

template<LEVEL_CONTAINER_IMPLS LevelContainerImplType> 
class LevelContainerImpl : public LevelContainer<LevelContainerImpl<LevelContainerImplType>> {};

template<>
class LevelContainerImpl<LEVEL_CONTAINER_IMPLS::STD_MAP> : public LevelContainer<LevelContainerImpl<LEVEL_CONTAINER_IMPLS::STD_MAP>> {
public:
    using Alctr = std::allocator_traits<PoolAllocator<Level>>;
    using MapType = std::map<PriceSide, Level*>;

    class iterator {
        using base_iter = MapType::iterator;
        base_iter it;

    public:
        using iterator_category = std::bidirectional_iterator_tag;
        using value_type        = Level;
        using difference_type   = std::ptrdiff_t;
        using pointer           = Level*;
        using reference         = Level&;

        iterator() = default;
        explicit iterator(base_iter b) : it(b) {}

        reference operator*() const { return *it->second; }
        pointer   operator->() const { return it->second; }

        iterator& operator++() { ++it; return *this; }
        iterator operator++(int) { auto tmp = *this; ++it; return tmp; }
        iterator& operator--() { --it; return *this; }
        iterator operator--(int) { auto tmp = *this; --it; return tmp; }

        bool operator==(const iterator& other) const { return it == other.it; }
        bool operator!=(const iterator& other) const { return it != other.it; }
    };

    LevelContainerImpl() = default;
    [[nodiscard]] auto* get_level(PriceSide priceSide) {
        auto [levelsItr, inserted] = _levels.insert({priceSide, nullptr});
        if(inserted) {
            Level* newLevel = Alctr::allocate(_levelAllocator, 1);
            Alctr::construct(_levelAllocator, newLevel, priceSide);
            levelsItr->second = newLevel;
        }
        return levelsItr->second;
    }
    void remove_level(PriceSide priceSide) {
        _levels.erase(priceSide);
    }
    const auto& get_levels() {
        return _levels;
    }
    auto* get_top_level() {
        return &(*begin());
    }
    iterator begin() { return iterator{_levels.begin()}; }
    iterator end() { return iterator{_levels.end()}; }

private:
    [[no_unique_address]] PoolAllocator<Level> _levelAllocator;
    MapType _levels;
};

template<>
class LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_SORTED_SET> : public LevelContainer<LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_SORTED_SET>> {
public:
    using Alctr = std::allocator_traits<PoolAllocator<Level>>;
    using SetType = boost::container::flat_set<PriceSide,std::less<>>;
    using HashMapType = ska::flat_hash_map<Price, Level*>;
    // using HashMapType = google::dense_hash_map<Price, Level*>;

    class iterator {
        using base_iter = SetType::iterator;
        base_iter it;
        HashMapType* m;

    public:
        using iterator_category = std::bidirectional_iterator_tag;
        using value_type        = Level;
        using difference_type   = std::ptrdiff_t;
        using pointer           = Level*;
        using reference         = Level&;

        iterator() = default;
        explicit iterator(base_iter b, HashMapType* hm) : it(b), m(hm) {}

        reference operator*() const { return *(*m)[it->get_price()]; }
        pointer   operator->() const { return (*m)[it->get_price()]; }

        iterator& operator++() { ++it; return *this; }
        iterator operator++(int) { auto tmp = *this; ++it; return tmp; }
        iterator& operator--() { --it; return *this; }
        iterator operator--(int) { auto tmp = *this; --it; return tmp; }

        bool operator==(const iterator& other) const { return it == other.it; }
        bool operator!=(const iterator& other) const { return it != other.it; }
    };
    LevelContainerImpl() = default;
    [[nodiscard]] auto* get_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();        
        const auto [levelsItr, inserted] = _levels.insert({price, nullptr});
        if(inserted) {
            Level* newLevel = Alctr::allocate(_levelAllocator, 1);
            Alctr::construct(_levelAllocator, newLevel, priceSide);
            levelsItr->second = newLevel;
            _sortedPrices.insert(priceSide);
        }
        return levelsItr->second;
    }
    void remove_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();
        auto levelsItr = _levels.find(price);
        Alctr::destroy(_levelAllocator, levelsItr->second);
        Alctr::deallocate(_levelAllocator, levelsItr->second, 1);
        _levels.erase(levelsItr);
        _sortedPrices.erase(priceSide);
    }
    const auto& get_levels() {
        return _levels;
    }
    auto* get_top_level() {
        return &(*begin());
    }
    iterator begin() { return iterator{_sortedPrices.begin(), &_levels}; }
    iterator end() { return iterator{_sortedPrices.end(), &_levels}; }

private:
    PoolAllocator<Level> _levelAllocator;
    HashMapType _levels;
    SetType _sortedPrices;
};

template<>
class LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_REVERSE_SORTED_SET> : public LevelContainer<LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_REVERSE_SORTED_SET>> {
public:
    using Alctr = std::allocator_traits<PoolAllocator<Level>>;
    using SetType = boost::container::flat_set<PriceSide,std::greater<>>;
    using HashMapType = ska::flat_hash_map<Price, Level*>;
    // using HashMapType = google::dense_hash_map<Price, Level*>;

    class iterator {
        using base_iter = SetType::reverse_iterator;
        base_iter it;
        HashMapType* m;

    public:
        using iterator_category = std::bidirectional_iterator_tag;
        using value_type        = Level;
        using difference_type   = std::ptrdiff_t;
        using pointer           = Level*;
        using reference         = Level&;

        iterator() = default;
        explicit iterator(base_iter b, HashMapType* hm) : it(b), m(hm) {}

        reference operator*() const { return *(*m)[it->get_price()]; }
        pointer   operator->() const { return (*m)[it->get_price()]; }

        iterator& operator++() { ++it; return *this; }
        iterator operator++(int) { auto tmp = *this; ++it; return tmp; }
        iterator& operator--() { --it; return *this; }
        iterator operator--(int) { auto tmp = *this; --it; return tmp; }

        bool operator==(const iterator& other) const { return it == other.it; }
        bool operator!=(const iterator& other) const { return it != other.it; }
    };
    LevelContainerImpl() = default;
    [[nodiscard]] auto* get_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();        
        const auto [levelsItr, inserted] = _levels.insert({price, nullptr});
        if(inserted) {
            Level* newLevel = Alctr::allocate(_levelAllocator, 1);
            Alctr::construct(_levelAllocator, newLevel, priceSide);
            levelsItr->second = newLevel;
            _sortedPrices.insert(priceSide);
        }
        return levelsItr->second;
    }
    void remove_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();
        auto levelsItr = _levels.find(price);
        Alctr::destroy(_levelAllocator, levelsItr->second);
        Alctr::deallocate(_levelAllocator, levelsItr->second, 1);
        _levels.erase(levelsItr);
        _sortedPrices.erase(priceSide);
    }
    const auto& get_levels() {
        return _levels;
    }
    auto* get_top_level() {
        return &(*begin());
    }
    iterator begin() { return iterator{_sortedPrices.rbegin(), &_levels}; }
    iterator end() { return iterator{_sortedPrices.rend(), &_levels}; }

private:
    PoolAllocator<Level> _levelAllocator;
    HashMapType _levels;
    SetType _sortedPrices;
};

template<>
class LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_REVERSE_SORTED_VECTOR> : public LevelContainer<LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_REVERSE_SORTED_VECTOR>> {
public:
    using Alctr = std::allocator_traits<PoolAllocator<Level>>;
    using SetType = std::vector<PriceSide>;
    using HashMapType = ska::flat_hash_map<Price, Level*>;
    // using HashMapType = google::dense_hash_map<Price, Level*>;

    class iterator {
        using base_iter = SetType::reverse_iterator;
        base_iter it;
        HashMapType* m;

    public:
        using iterator_category = std::bidirectional_iterator_tag;
        using value_type        = Level;
        using difference_type   = std::ptrdiff_t;
        using pointer           = Level*;
        using reference         = Level&;

        iterator() = default;
        explicit iterator(base_iter b, HashMapType* hm) : it(b), m(hm) {}

        reference operator*() const { return *(*m)[it->get_price()]; }
        pointer   operator->() const { return (*m)[it->get_price()]; }

        iterator& operator++() { ++it; return *this; }
        iterator operator++(int) { auto tmp = *this; ++it; return tmp; }
        iterator& operator--() { --it; return *this; }
        iterator operator--(int) { auto tmp = *this; --it; return tmp; }

        bool operator==(const iterator& other) const { return it == other.it; }
        bool operator!=(const iterator& other) const { return it != other.it; }
    };
    LevelContainerImpl() = default;
    [[nodiscard]] auto* get_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();        
        const auto [levelsItr, inserted] = _levels.insert({price, nullptr});
        if(inserted) {
            Level* newLevel = Alctr::allocate(_levelAllocator, 1);
            Alctr::construct(_levelAllocator, newLevel, priceSide);
            levelsItr->second = newLevel;
            auto posForInsertion = std::lower_bound(_sortedPrices.begin(), _sortedPrices.end(), priceSide, std::greater<>());
            _sortedPrices.insert(posForInsertion, priceSide);
        }
        return levelsItr->second;
    }
    void remove_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();
        auto levelsItr = _levels.find(price);
        Alctr::destroy(_levelAllocator, levelsItr->second);
        Alctr::deallocate(_levelAllocator, levelsItr->second, 1);
        _levels.erase(levelsItr);
        auto posForErasure = std::find(_sortedPrices.begin(), _sortedPrices.end(), priceSide);
        _sortedPrices.erase(posForErasure);
    }
    const auto& get_levels() {
        return _levels;
    }
    auto* get_top_level() {
        return &(*begin());
    }
    iterator begin() { return iterator{_sortedPrices.rbegin(), &_levels}; }
    iterator end() { return iterator{_sortedPrices.rend(), &_levels}; }

private:
    PoolAllocator<Level> _levelAllocator;
    HashMapType _levels;
    SetType _sortedPrices;
};

template<>
class LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_SORTED_LIST> : public LevelContainer<LevelContainerImpl<LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_SORTED_LIST>> {
public:
    struct LevelNode {
        LevelNode* next = nullptr;
        LevelNode* prev = nullptr;
        Level level;
        LevelNode(PriceSide priceSide) : level(priceSide), next(nullptr),prev(nullptr) {};
        ~LevelNode() {
            next = nullptr;
            prev = nullptr;
        }
    };
    struct LevelList {
        LevelNode* head = nullptr;
        LevelNode* tail = nullptr;
        size_t length() {
            size_t len = 0;
            LevelNode* curr = head;
            while(curr) { len++; curr = curr->next; }
            return len;
        }
        void insert(LevelNode* node) {
            totalLevelAdds++;
            static int counter = 0;
            if(head == nullptr) {
                counter++;
                head = node;
                tail = node;
                node->next = nullptr;
                node->prev = nullptr;
            } else {
                LevelNode* curr = head;
                const auto& nodePriceSide = node->level.get_price_side();
                int32_t currcount = 0;
                
                static int iterations = 0;
                iterations++;
                static int total = 0;
                total++;
                static int gt5 = 0;
                while(curr != nullptr && (curr->level.get_price_side() < nodePriceSide)) {
                    currcount++;
                    curr = curr->next;
                }      
                counter+=currcount;
                if(currcount > 5) {
                    gt5++;
                    int x = rand() % 1000;
                    if(x==0) {
                    std::cout<<"Average iterations for insert in sorted list = "<<((double)counter/totalLevelAdds)<<" currcount="<<currcount<<"\n";
                    std::cout<<"Average gt5 orders = "<<((double)gt5/totalLevelAdds)<<"\n";
                    }
                }
                if(curr == head) {
                    node->next = head;
                    node->prev = nullptr;
                    head->prev = node;
                    head = node;
                } else if(curr == nullptr) [[unlikely]] {
                    // insert at end
                    node->next = nullptr;
                    node->prev = tail;
                    tail->next = node;
                    tail = node;  
                } else {
                    // insert in middle
                    node->next = curr;
                    node->prev = curr->prev;
                    curr->prev->next = node;
                    curr->prev = node;
                }
            }
        }
        void erase(LevelNode* node) {
            if(node->prev) [[likely]] {
                node->prev->next = node->next;
            } else {
                head = node->next;
            }
            if(node->next) [[likely]] {
                node->next->prev = node->prev;
            } else {
                tail = node->prev;
            }
            node->next = nullptr;
            node->prev = nullptr;
        }
        LevelNode* begin() const {
            return head;
        }
        LevelNode* end() const {
            return tail;
        }
    };
    using Alctr = std::allocator_traits<PoolAllocator<LevelNode>>;
    using HashMapType = ska::flat_hash_map<Price, LevelNode*>;

    class iterator {
        LevelNode* it;

    public:
        using iterator_category = std::bidirectional_iterator_tag;
        using value_type        = LevelNode;
        using difference_type   = std::ptrdiff_t;
        using pointer           = LevelNode*;
        using reference         = LevelNode&;

        explicit iterator(LevelNode* levelNode_) : it(levelNode_) {}

        reference operator*() const { return *it; }
        pointer   operator->() const { return it; }

        iterator& operator++() { it = it->next; return *this; }
        iterator operator++(int) { auto tmp = *this; it = it->next; return tmp; }
        iterator& operator--() { it = it->prev; return *this; }
        iterator operator--(int) { auto tmp = *this; it = it->prev; return tmp; }

        bool operator==(const iterator& other) const { return it == other.it; }
        bool operator!=(const iterator& other) const { return it != other.it; }
    };
    LevelContainerImpl() = default;
    [[nodiscard]] auto* get_level(PriceSide priceSide) {
        const auto price= priceSide.get_price();        
        LevelNode* level = nullptr;
        const auto [levelsItr, inserted] = _levels.insert({price, level});
        if(inserted) {
            LevelNode* newLevel = Alctr::allocate(_levelAllocator, 1);
            Alctr::construct(_levelAllocator, newLevel, priceSide);
            levelsItr->second = newLevel;
            _sortedLevels.insert(newLevel);
        }
        return &(levelsItr->second->level);
    }
    void remove_level(PriceSide priceSide) {
        totalLevelRemoves++;
        const auto price= priceSide.get_price();
        auto levelsItr = _levels.find(price);    
        _sortedLevels.erase(levelsItr->second);
        Alctr::destroy(_levelAllocator, levelsItr->second);
        Alctr::deallocate(_levelAllocator, levelsItr->second, 1);
        _levels.erase(levelsItr);
    }
    const auto& get_levels() {
        return _levels;
    }
    auto* get_top_level() {
        auto* head = _sortedLevels.begin();
        return (head ? &head->level : nullptr);
    }
    iterator begin() { return iterator{_sortedLevels.begin()}; }
    iterator end() { return iterator{_sortedLevels.end()}; }

private:
    [[no_unique_address]] PoolAllocator<LevelNode> _levelAllocator;
    HashMapType _levels;
    LevelList _sortedLevels;
    
};


struct ModifyMsgProperties {
    bool isPriceSameQtyDecrease = false;
    bool isNewQtyDeltaQty = false;
    bool isOrderIdChanged = false;
    constexpr ModifyMsgProperties(bool isPriceSameQtyDecrease_, bool isNewQtyDeltaQty_, bool isOrderIdChanged_ = false) : isPriceSameQtyDecrease(isPriceSameQtyDecrease_), isNewQtyDeltaQty(isNewQtyDeltaQty_), isOrderIdChanged(isOrderIdChanged_) {}
};

template<typename Allocator = std::allocator<OrderNode>, auto LevelContainerImplType = LEVEL_CONTAINER_IMPLS::HASHMAP_WITH_REVERSE_SORTED_SET>
class OrderBook {
public:
    using OrderMapType = ska::flat_hash_map<OrderId, OrderNode*>;
    // using OrderMapType = google::dense_hash_map<OrderId, OrderNode*>;
    template<typename ...Args>
    constexpr OrderBook(Args&&...args) {
        _levelContainers[0] = std::make_unique<LevelContainerImpl<LevelContainerImplType>>(std::forward<Args>(args)...);
        _levelContainers[1] = std::make_unique<LevelContainerImpl<LevelContainerImplType>>(std::forward<Args>(args)...);
    }
    void add_order(OrderId orderId, Price price, Quantity qty, Side side) {
        auto* newOrderLevel = get_level_container(side)->get_level(PriceSide{price, side});
        auto* newOrderNode = Alctr::allocate(_objectNodeAllocator, 1);
        Alctr::construct(_objectNodeAllocator, newOrderNode, orderId, price, qty, side);
        newOrderLevel->add_order_to_level(newOrderNode);
        _orderNodes[orderId] = newOrderNode; 
    }
    template<ModifyMsgProperties prop>
    void modify_order(OrderId orderId, Price newPrice, Quantity newQty, OrderId newOrderId = 0) {
        auto orderNodesItr = _orderNodes.find(orderId);
        if(orderNodesItr == _orderNodes.end()) {
            std::cout << "orderId=" << orderId << " not found for modify" << std::endl;
        }
        auto* orderNode = orderNodesItr->second;

        if constexpr (prop.isOrderIdChanged) {
            _orderNodes.erase(orderNodesItr);
            _orderNodes[newOrderId] = orderNode;
            orderNode->id = newOrderId;
        }
        auto* orderLevel = orderNode->orderLevel;
        const auto side = orderNode->side;
        const auto oldQty = orderNode->qty;
        if constexpr (prop.isNewQtyDeltaQty) {
            newQty = oldQty - newQty;
        }

        /* if price same qty decrease or qty increase but only one node in level , just update orderNode and level */
        if constexpr (prop.isPriceSameQtyDecrease) {
            totalSizeReduced+=newQty;
            orderLevel->modify_qty(oldQty, newQty);
            assert(newQty > 0);
            orderNode->qty = newQty;
            return;
        }
        const bool priceChange = (orderNode->price != newPrice);
        if(!priceChange && (oldQty > newQty || oldQty == orderLevel->get_qty())) {
            orderLevel->modify_qty(oldQty, newQty);
            orderNode->qty = newQty;
            return;
        }
        /* if price change or qty increase , remove orderNode from old level to new level */
        orderLevel->remove_order_from_level(orderNode);
        if(orderLevel->get_qty() == 0) {
            assert(oldQty == orderNode->qty);
            get_level_container(side)->remove_level(PriceSide{orderNode->price,side});
        }
        orderNode->price = newPrice;
        orderNode->qty = newQty;
        auto* newOrderLevel = (priceChange) ? get_level_container(side)->get_level(PriceSide{newPrice, side}) : orderLevel;
        newOrderLevel->add_order_to_level(orderNode);

    }
    void cancel_order(OrderId orderId) {
        auto orderNodesItr = _orderNodes.find(orderId);
        if(orderNodesItr == _orderNodes.end()) {
            // throw std::runtime_error(std::format("orderId={} not found for cancel", orderId));
            std::cout << "orderId=" << orderId << " not found for cancel" << std::endl;
            return ;
        }
        OrderNode* orderNodeToDelete = orderNodesItr->second;
        totalCancelled+= orderNodeToDelete->qty;
        
        
        auto* orderLevel = orderNodeToDelete->orderLevel;
        orderLevel->remove_order_from_level(orderNodeToDelete);
        if(orderLevel->get_qty() == 0) {
            get_level_container(orderNodeToDelete->side)->remove_level(PriceSide{orderNodeToDelete->price,orderNodeToDelete->side});
        }
        Alctr::destroy(_objectNodeAllocator, orderNodeToDelete);
        Alctr::deallocate(_objectNodeAllocator, orderNodeToDelete, 1);
        _orderNodes.erase(orderNodesItr);
    }
    void execute_order(OrderId orderId, Quantity executedQty) {
        /* if fully executed , cancel order */
        auto orderNodesItr = _orderNodes.find(orderId);
        if(orderNodesItr == _orderNodes.end()) {
            // throw std::runtime_error(std::format("orderId={} not found for cancel", orderId));
            std::cout << "orderId=" << orderId << " not found for execute" << std::endl;
            return;
        }
        auto* orderNodeToExecute = orderNodesItr->second;
        auto* orderLevel = orderNodeToExecute->orderLevel;
        const auto oldQty = orderNodeToExecute->qty;
        const auto newQty = oldQty - executedQty;
        /* if fully executed , cancel order */
        totalExecuted+=executedQty;
        if(executedQty == oldQty) {
            orderLevel->remove_order_from_level(orderNodeToExecute);
            if(orderLevel->get_qty() == 0) {
                get_level_container(orderNodeToExecute->side)->remove_level(PriceSide{orderNodeToExecute->price, orderNodeToExecute->side});
            }
            Alctr::destroy(_objectNodeAllocator, orderNodeToExecute);
            Alctr::deallocate(_objectNodeAllocator, orderNodeToExecute, 1);
            _orderNodes.erase(orderNodesItr);
        } else {
            orderLevel->modify_qty(oldQty, newQty);
            orderNodeToExecute->qty = newQty;
        }
    }
    OrderNode* get_order(OrderId orderId) {
        auto it = _orderNodes.find(orderId);
        if(it!=_orderNodes.end()) {
            return it->second;
        }
        return nullptr;
    }
    Level* get_top_bid_level() {
        return get_level_container(Side::BUY)->get_top_level();
    }
    Level* get_top_ask_level() {
        return get_level_container(Side::SELL)->get_top_level();
    }
    void print() {
        get_level_container(Side::BUY)->print();
        get_level_container(Side::SELL)->print();
    }
    size_t level_size(Side side) {
        return get_level_container(side)->num_levels();
    }
private:
    using LevelContainerType = LevelContainer<LevelContainerImpl<LevelContainerImplType>>;
    using Alctr = typename std::allocator_traits<Allocator>;
    [[no_unique_address]] Allocator _objectNodeAllocator;
    std::array<std::unique_ptr<LevelContainerType>, 2> _levelContainers;
    OrderMapType _orderNodes;
    [[nodiscard]] auto& get_level_container(Side side) noexcept {
        return _levelContainers[static_cast<uint8_t>(side)];
    }
};

class Instrument {
public:
    constexpr Instrument() = default;
    constexpr Instrument(uint16_t id_) : _id(id_),_orderBook() {
    }
    [[nodiscard]] auto& get_book() noexcept {
        return _orderBook;
    }
private:
    uint16_t _id = 0;
    OrderBook<PoolAllocator<OrderNode>, currentLevelContainerImplType> _orderBook;
};

Instrument& get_inst(uint16_t stockLocate) {
    static std::array<Instrument,std::numeric_limits<uint16_t>::max()> instruments = []{
        std::array<Instrument,std::numeric_limits<uint16_t>::max()> arr;
        for(uint16_t i = 0; i < std::numeric_limits<uint16_t>::max(); i++) {
            arr[i] = Instrument(i);
        }
        return arr;
    }();
    return instruments[stockLocate];
}