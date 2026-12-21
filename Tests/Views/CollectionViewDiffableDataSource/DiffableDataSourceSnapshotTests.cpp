#include "UiUi/Views/CollectionViewDiffableDataSource/DiffableDataSourceSnapshot.h"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using Snapshot = uiui::DiffableDataSourceSnapshot<int, int>;

void checkSection(const Snapshot &snapshot, int section, const std::vector<int> &items) {
    if (snapshot.numberOfItemsInSection(section) != items.size() ||
        snapshot.itemIdentifiersInSection(section) != items) {
        throw std::runtime_error("Unexpected section contents or count");
    }
}

void testSectionCounts() {
    Snapshot snapshot;
    snapshot.appendSections({1, 2, 3});
    snapshot.appendItems({10, 11}, 1);
    snapshot.appendItems({30}, 3);
    checkSection(snapshot, 2, {});

    snapshot.appendItems({20, 21, 22}, 2);
    const auto copy = snapshot;
    snapshot.moveItemBeforeItem(20, 30);
    checkSection(copy, 2, {20, 21, 22});
    checkSection(snapshot, 2, {21, 22});
    checkSection(snapshot, 3, {20, 30});

    snapshot.deleteSections({2});
    checkSection(snapshot, 3, {20, 30});
    try {
        snapshot.numberOfItemsInSection(2);
    } catch (const std::logic_error &) {
        return;
    }
    throw std::runtime_error("Expected a missing section to throw");
}
} // namespace

int main() {
    try {
        testSectionCounts();
        std::cout << "Diffable data source snapshot tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
