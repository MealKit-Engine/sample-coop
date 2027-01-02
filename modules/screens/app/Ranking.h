// Vendored copy of module-screens 0.6.1; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "screens/app/Screens.h"

#include <algorithm>
#include <array>

namespace screens {

// The order, places and scores of the results rows; order[i] is the player of row i. Best score first (player index order on ties), equal
// scores share a place and everyone in first place is a winner. noWinner: the same order, with no places and no winner
inline void rankResults(const std::array<mealkit::u32, mealkit::session::kMaxPlayers>& score, mealkit::u32 count, bool lowestFirst, bool noWinner,
                        std::array<mealkit::u32, mealkit::session::kMaxPlayers>& order, ResultsVm& results) {
    count = std::min<mealkit::u32>(count, mealkit::session::kMaxPlayers);
    for (mealkit::u32 i = 0; i < count; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.begin() + count, [&](mealkit::u32 a, mealkit::u32 b) {
        return lowestFirst ? score[a] < score[b] : score[a] > score[b];
    });
    results.rowsCount = count;
    for (mealkit::u32 i = 0; i < count; ++i) {
        ResultRowVm& row = results.rows[i];
        row.score = score[order[i]];
        row.rank = i > 0 && score[order[i]] == score[order[i - 1]] ? results.rows[i - 1].rank : i + 1;
        row.winner = !noWinner && row.rank == 1;
        row.ranked = !noWinner;
    }
}

} // namespace screens
