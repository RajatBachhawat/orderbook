#include "book.hpp"
#include <chrono>
#include <random>
#include <iostream>

int main() {
    static constexpr ModifyMsgProperties modifyProps = ModifyMsgProperties{false, false};
    // Instrument inst1{"neha"};
    // Side side = Side::BUY;
    // Price price = 10000;
    // Quantity qty = 50;
    // auto& book = inst1.get_book();
    // book.add_order(1, price + 1, qty , Side::SELL);
    // book.add_order(2, price + 6, qty +5 , Side::SELL);
    // std::cout << "added 1 and 2\n";
    // book.print();
    // book.add_order(3, price*10, qty*10 , Side::SELL);
    // logger.log_debug(std::format("top ask: {}", *book.get_top_ask_level()));
    // std::cout << "added 3\n";
    // book.print();
    // book.modify_orderb(2,price*10,qty*10);
    // std::cout << "modified 2\n";
    // book.print();
    // book.cancel_order(3);
    // std::cout << "canceled 3\n";
    // book.print();
    // book.cancel_order(2);
    // std::cout << "canceled 2\n";
    // book.print();
    // book.cancel_order(1);
    // std::cout << "canceled 1\n";
    // book.print();

    // book.add_order(4,price,qty,Side::SELL);
    // book.add_order(5,price,qty,Side::SELL);
    // book.print();
    using Clock = std::chrono::high_resolution_clock;
    using namespace std::chrono;

    constexpr int WARMUP = 1'000'000;   // warmup iterations
    constexpr int N      = 10'000'000;  // measured iterations

    Instrument inst{"BENCH"};
    auto& book = inst.get_book();

    std::mt19937_64 rng{std::random_device{}()};
    std::uniform_int_distribution<int> op_dist(0, 2);   // 0=add,1=cancel,2=modify
    std::uniform_int_distribution<int> qty_dist(1, 1000);
    std::uniform_int_distribution<int> price_dist(10, 10'000);

    std::vector<OrderId> active_orders;
    active_orders.reserve(WARMUP + N);
    OrderId next_order_id = 1;

    // -----------------------
    // Warm-up loop
    // -----------------------
    for (int i = 0; i < WARMUP; ++i) {
        int op;
        if (active_orders.empty()) {
            op = 0;
        } else {
            op = op_dist(rng);
        }

        if (op == 0) { // add
            auto price = price_dist(rng);
            auto qty   = qty_dist(rng);
            book.add_order(next_order_id++, price, qty, Side::BUY);
            active_orders.push_back(next_order_id-1);

        } else if (op == 1) { // cancel
            size_t idx = rng() % active_orders.size();
            auto id = active_orders[idx];
            book.cancel_order(id);
            active_orders[idx] = active_orders.back();
            active_orders.pop_back();

        } else { // modify
            size_t idx = rng() % active_orders.size();
            auto id = active_orders[idx];
            OrderNode* ord = book.get_order(id);
            if (!ord) continue;
            Price newPrice = (rng() & 1) ? price_dist(rng) : ord->price;
            Quantity newQty = (rng() & 1) ? qty_dist(rng) : ord->qty;
            book.modify_order<modifyProps>(id, newPrice, newQty);
        }
    }

    // -----------------------
    // Measurement loop
    // -----------------------
    std::vector<long long> add_times, cancel_times, modify_times;
    add_times.reserve(N/3);
    cancel_times.reserve(N/3);
    modify_times.reserve(N/3);

    auto t0 = Clock::now();

    for (int i = 0; i < N; ++i) {
        int op;
        if (active_orders.empty()) {
            op = 0;
        } else {
            op = op_dist(rng);
        }

        if (op == 0) { // add
            auto price = price_dist(rng);
            auto qty   = qty_dist(rng);
            auto id    = next_order_id++;

            auto t1 = Clock::now();
            book.add_order(id, price, qty, Side::BUY);
            auto t2 = Clock::now();

            add_times.push_back(duration_cast<nanoseconds>(t2 - t1).count());
            active_orders.push_back(id);

        } else if (op == 1) { // cancel
            size_t idx = rng() % active_orders.size();
            auto id = active_orders[idx];

            auto t1 = Clock::now();
            book.cancel_order(id);
            auto t2 = Clock::now();

            cancel_times.push_back(duration_cast<nanoseconds>(t2 - t1).count());

            active_orders[idx] = active_orders.back();
            active_orders.pop_back();

        } else { // modify
            size_t idx = rng() % active_orders.size();
            auto id = active_orders[idx];

            OrderNode* ord = book.get_order(id);
            if (!ord) continue;

            Price newPrice  = (rng() & 1) ? price_dist(rng) : ord->price;
            Quantity newQty = (rng() & 1) ? qty_dist(rng)   : ord->qty;

            auto t1 = Clock::now();
            book.modify_order<modifyProps>(id, newPrice, newQty);
            auto t2 = Clock::now();

            modify_times.push_back(duration_cast<nanoseconds>(t2 - t1).count());
        }
    }

    auto t1 = Clock::now();
    auto total_ns = duration_cast<nanoseconds>(t1 - t0).count();

    auto median = [](std::vector<long long>& v) -> long long {
        if (v.empty()) return 0;
        std::nth_element(v.begin(), v.begin() + v.size()/2, v.end());
        return v[v.size()/2];
    };

    std::cout << "Benchmark complete:\n";
    std::cout << " Adds    : " << add_times.size()
              << " median " << median(add_times) << " ns\n";
    std::cout << " Cancels : " << cancel_times.size()
              << " median " << median(cancel_times) << " ns\n";
    std::cout << " Modifies: " << modify_times.size()
              << " median " << median(modify_times) << " ns\n";
    std::cout << " Total time: " << total_ns/1e6 << " ms\n";
   
}