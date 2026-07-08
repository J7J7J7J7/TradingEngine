#include <cassert>
#include <iostream>

#include "utils/Metrics.h"

int main() {
    trading::Metrics metrics;

    metrics.incrementActiveConnections();
    metrics.incrementActiveConnections();
    metrics.decrementActiveConnections();
    metrics.incrementTotalConnections();
    metrics.incrementTotalMessages();
    metrics.incrementTotalOrders();
    metrics.incrementTotalCancels();
    metrics.incrementTotalQueries();
    metrics.incrementTotalTrades(3);
    metrics.incrementTotalErrors();

    trading::MetricsSnapshot snapshot = metrics.snapshot();
    assert(snapshot.active_connections == 1);
    assert(snapshot.total_connections == 1);
    assert(snapshot.total_messages == 1);
    assert(snapshot.total_orders == 1);
    assert(snapshot.total_cancels == 1);
    assert(snapshot.total_queries == 1);
    assert(snapshot.total_trades == 3);
    assert(snapshot.total_errors == 1);

    metrics.startReporter(1);
    metrics.stopReporter();
    metrics.stopReporter();

    std::cout << "test_metrics passed\n";
    return 0;
}
