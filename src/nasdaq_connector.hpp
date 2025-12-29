#pragma once
#include "flat_hash_map.hpp"
#include "itch_reader.hpp"
#include "book.hpp"
#include <cstdint>
#include <limits>


void handleAddOrderMessage(ITCH::AddOrderMessage const & msg) {
    auto orderArgs = std::make_tuple(
        msg.orderReferenceNumber,
        msg.stockLocate,
        msg.timestamp,
        msg.buySellIndicator, 
        msg.shares,
        msg.price,
        nullptr,
        nullptr
    );
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.add_order(msg.orderReferenceNumber, msg.price, msg.shares, msg.buySellIndicator == ITCH::Side::BUY ? Side::BUY : Side::SELL);
}

void handleAddOrderMPIDAttributionMessage(ITCH::AddOrderMPIDAttributionMessage const & msg) {
    auto orderArgs = std::make_tuple(
        msg.orderReferenceNumber,
        msg.stockLocate,
        msg.timestamp,
        msg.buySellIndicator,
        msg.shares,
        msg.price,
        nullptr,
        nullptr
    );
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.add_order(msg.orderReferenceNumber, msg.price, msg.shares, msg.buySellIndicator == ITCH::Side::BUY ? Side::BUY : Side::SELL);
}

void handleOrderExecutedMessage(ITCH::OrderExecutedMessage const & msg) {
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.execute_order(msg.orderReferenceNumber, msg.executedShares);
}

void handleOrderExecutedWithPriceMessage(ITCH::OrderExecutedWithPriceMessage const & msg) {
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.execute_order(msg.orderReferenceNumber, msg.executedShares);
}

void handleOrderCancelMessage(ITCH::OrderCancelMessage const & msg) {
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.modify_order<ModifyMsgProperties{true,true}>(msg.orderReferenceNumber, 0, msg.cancelledShares);
}

void handleOrderDeleteMessage(ITCH::OrderDeleteMessage const & msg) {
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.cancel_order(msg.orderReferenceNumber);
}

void handleOrderReplaceMessage(ITCH::OrderReplaceMessage const & msg) {
    Instrument& inst = get_inst(msg.stockLocate);
    auto& book = inst.get_book();
    book.modify_order<ModifyMsgProperties{false,false,true}>(msg.originalOrderReferenceNumber, msg.price, msg.shares, msg.newOrderReferenceNumber);
}