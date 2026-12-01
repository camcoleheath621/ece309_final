// src/memory/context_builder.cpp — YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"
#include <utility>  // provides std::pair

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    // TODO: total the tokens; if they fit, keep everything. Otherwise push
    // every unprotected item onto a MinHeap keyed on (drop_rank(role), index)
    // and pop/drop until the total fits or the heap is empty.
    //
    // Clues:
    //  * Heap entries:  MinHeap<std::pair<int, std::size_t>> heap;
    //    std::pair compares .first, then .second, which is exactly
    //    "lowest rank first, then oldest first".
    //  * "The last keep_recent items" start at index items.size() - keep_recent,
    //    but these are unsigned: if keep_recent > items.size() that
    //    subtraction wraps around to a huge number. Handle that case first.
    //  * A vector<bool> keep(items.size(), true) makes the final pass easy:
    //    collect the indices still marked true, in ascending order.
    //  * total_tokens is the sum of the KEPT items; over_budget is
    //    total_tokens > budget.

    // Track the total number of tokens
    std::size_t token_total = 0;
    
    // Calculate each message's token count
    for(const ContextItem& item : items) {
        token_total += item.tokens; // add this items token count   
    }

    std::size_t recent_start = 0; // Default to protecting all items as recent

    // Only subtract when keep_recent is smaller than the number of items
    if (keep_recent < items.size()) {
        recent_start = items.size() - keep_recent;
    }

    // Store candidates by rank and index
    MinHeap<std::pair<int, std::size_t>> heap;

    // Check each message for protection
    for (std:: size_t i = 0; i < items.size(); ++i) {
        bool protected_item = items[i].role == Role::System || 
                              items[i].pinned ||
                              i >= recent_start;
        // Add only unprotexted messages to the removal heap
        if(!protected_item) {
            heap.push({drop_rank(items[i].role), i});
        }
    }

    // Use vector to initially keep every message
    std::vector<bool> keep(items.size(), true); 

    // Drop candidates until the tokens fit or no more candidates remain
    while (token_total > budget && !heap.empty()) {
        auto candidate = heap.pop();            // Pop the next candidate from the heap
        std::size_t index = candidate.second;   // Get its message index
        keep[index] = false;                    // Mark the message as dropped
        token_total -= items[index].tokens;     // Subtract its token count
    }

    // Store the selection result
    ContextPlan plan;

    // Collect retained indices in their original order
    for (std::size_t i = 0; i < keep.size(); ++i) {
        // Include this index only if the message was kept
        if(keep[i]) {
            plan.keep.push_back(i); // add the message's index
        }
    }

    // Record the remaining token count and budget in plan
    plan.total_tokens = token_total;
    plan.over_budget = token_total > budget;

    return plan;
}
