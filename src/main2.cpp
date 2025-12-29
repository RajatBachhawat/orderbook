#include <cstdint>
#include <iostream>
#include <limits>
#include "book.hpp"
#include "itch_reader.hpp"
#include "nasdaq_connector.hpp"

#define BENCH 1

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " itch_filename [snapshot_timestamp...]" << std::endl;
        std::cout << "\n" << "where" << '\n'
            << "\t" << "itch_filename: a NasdaqTotalViewITCH file in BinaryFILE format" << '\n'
            << "\t" << "snapshot_timestamp: time, in nanoseconds since midnight, at which to print a snapshot of the order book"
            << std::endl;
        return EXIT_FAILURE;
    }

    char const * itchFilename = argv[1];
#if BENCH
    std::cout << "Processing " << itchFilename << std::endl;
#endif

#if !BENCH
    // store timestamp args in order
    std::vector<ITCH::Timestamp_t> timestamps;
    for (int i = 2; i < argc; ++i) {
        timestamps.push_back(ITCH::Parser::strToTimestamp(argv[i]));
    }
    sort(timestamps.begin(),
            timestamps.end(),
            [](ITCH::Timestamp_t a, ITCH::Timestamp_t b) { return b < a; });
#endif

    ITCH::Reader reader(itchFilename, 16384);
    // boost::object_pool<OrderBook> booksmem;
    // google::dense_hash_map<uint16_t, OrderBook*> books;
    // books.set_empty_key(0);
    // books.set_deleted_key(-1);
    char const * messageData;

#if BENCH
    using std::chrono::high_resolution_clock;
    using std::chrono::duration_cast;
    using std::chrono::duration;
    using std::chrono::milliseconds;
    long long messageCount = 0;
    auto t1 = high_resolution_clock::now();
#endif

    while((messageData = reader.nextMessage())) {
#if !BENCH
        ITCH::Timestamp_t messageTimestamp = ITCH::Parser::getDataTimestamp(messageData);
        if (!timestamps.empty()) {
            ITCH::Timestamp_t nextCaptureTimestamp = timestamps.back();
            if (messageTimestamp > nextCaptureTimestamp) [[unlikely]] {
                std::string snapshotFilename;
                snapshotFilename.append(itchFilename);
                snapshotFilename.append(std::to_string(nextCaptureTimestamp));
                snapshotFilename.append(".csv");
                std::ofstream os(snapshotFilename.c_str());
                for(uint16_t stockLocate = 1; stockLocate < std::numeric_limits<uint16_t>::max(); ++stockLocate) {
                    auto& inst = get_inst(stockLocate);
                    auto& book = inst.get_book();
                    book.print();
                }
                timestamps.pop_back();
            }
        }
#endif

        ITCH::MessageType_t messageType = ITCH::Parser::getDataMessageType(messageData);
        switch (messageType) {
            [[likely]] case ITCH::AddOrderMessageType: {
                ITCH::AddOrderMessage m = ITCH::Parser::createAddOrderMessage(messageData);
                // std::cout << "Add Order: " << m.orderReferenceNumber << " " << m.price << " " << m.shares << " " << (m.buySellIndicator == ITCH::Side::BUY ? "BUY" : "SELL") << "\n";
                handleAddOrderMessage(m);
                break;
            }
            [[unlikely]] case ITCH::AddOrderMPIDAttributionMessageType: {
                ITCH::AddOrderMPIDAttributionMessage m = ITCH::Parser::createAddOrderMPIDAttributionMessage(messageData);
                // std::cout << "Add Order (MPID): " << m.orderReferenceNumber << " " << m.price << " " << m.shares << " " << (m.buySellIndicator == ITCH::Side::BUY ? "BUY" : "SELL") << "\n";
                handleAddOrderMPIDAttributionMessage(m);
                break;
            }
            case ITCH::OrderExecutedMessageType: {
                ITCH::OrderExecutedMessage m = ITCH::Parser::createOrderExecutedMessage(messageData);
                // std::cout << "Order Executed: " << m.orderReferenceNumber << " " << m.executedShares << "\n";
                handleOrderExecutedMessage(m);
                break;
            }
            case ITCH::OrderExecutedWithPriceMessageType: {
                ITCH::OrderExecutedWithPriceMessage m = ITCH::Parser::createOrderExecutedWithPriceMessage(messageData);
                // std::cout << "Order Executed (with price): " << m.orderReferenceNumber << " " << m.executedShares << " " << m.executionPrice << "\n";
                handleOrderExecutedWithPriceMessage(m);
                break;
            }
            case ITCH::OrderCancelMessageType: {
                ITCH::OrderCancelMessage m = ITCH::Parser::createOrderCancelMessage(messageData);
                // std::cout << "Order Cancel: " << m.orderReferenceNumber << " " << m.cancelledShares << "\n";
                handleOrderCancelMessage(m);
                break;
            }
            [[likely]] case ITCH::OrderDeleteMessageType: {
                ITCH::OrderDeleteMessage m = ITCH::Parser::createOrderDeleteMessage(messageData);
                // std::cout << "Order Delete: " << m.orderReferenceNumber << "\n";
                handleOrderDeleteMessage(m);
                break;
            }
            case ITCH::OrderReplaceMessageType: {
                ITCH::OrderReplaceMessage m = ITCH::Parser::createOrderReplaceMessage(messageData);
                // std::cout << "Order Replace: " << m.originalOrderReferenceNumber << " -> " << m.newOrderReferenceNumber << "\n";
                handleOrderReplaceMessage(m);
                break;
            }
            default: {
                break;
            }
        };
#if BENCH
    ++messageCount;
#endif
    }

#if BENCH
    auto t2 = high_resolution_clock::now();
    std::cout << "processed " << messageCount << " messages (" << reader.getTotalBytesRead()  << " bytes) in " << duration_cast<milliseconds>(t2 - t1).count() << " milliseconds" << std::endl;
     std::cout<<totalCancelled<<" "<<totalExecuted<<" "<<totalSizeReduced<<" "<<totalLevelAdds<<" "<<totalLevelRemoves<<"\n";
#endif
}