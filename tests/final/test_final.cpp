// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <cmath>
#include <random>
#include <algorithm>
#include <chrono> 
#include <functional> 
#include <iostream> 
#include <numeric> 
#include <stdexcept>
#include <limits>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

// Test 9: Check AVL height after sequential insertions and random removals
TEST(bst_avl_large_workload) {
    MemoryIndex tree; // Create an empty tree

    constexpr std::uint64_t record_count = 10000; // Number of records to test
    const auto max_height = static_cast<std::size_t>(
        std::ceil(1.45 * std::log2(record_count + 2))); // Conservative AVL height limit

    // Insert IDs from 1 through 10000
    for (std:: uint64_t id = 1; id <= record_count; ++id) {
        REQUIRE(tree.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    }

    // Check the size and height after insertion
    CHECK_EQ(tree.size(), std::size_t{record_count});
    CHECK(tree.height() <= max_height);

    // Verify the stored records
    for (std::uint64_t id = 1; id <= record_count; ++id) {
        const MemoryRecord* rec = tree.find(id);        // lookup current ID
        REQUIRE(rec != nullptr);    // stop test if record is missing
        CHECK_EQ(rec->id, id);      // check the stored ID
        CHECK_EQ(rec->text, "m" + std::to_string(id));  // check the stored text
    }

    // Create a vector holding the IDs to remove
    std::vector<std::uint64_t> removal_ids;

    // Fill vector with all ID's
    for(std::uint64_t id = 1; id <= record_count; ++id) {
        removal_ids.push_back(id);
    }

    // Create a random number generator with a fixed seed
    constexpr std::mt19937::result_type random_seed = 309;  // Seed for repeatable shuffling
    std::mt19937 generator(random_seed);                    // Initialize the generator

    // Shuffle those IDs
    std::shuffle(removal_ids.begin(), removal_ids.end(), generator);

    // Track expected number of records
    std::size_t remaining = tree.size();

    // Remove each ID in the shuffled order
    for(std::uint64_t id : removal_ids) {
        REQUIRE(tree.remove(id));   // require removal to succeed
        --remaining;                // update the expected size

        // Calculate the bound for the remaining records
        const auto height_limit = static_cast<std::size_t>(
        std::ceil(1.45 * std::log2(remaining + 2))); 
        
        // Verify the tree after the removal
        CHECK(tree.find(id) == nullptr);        // verify this ID is gone
        CHECK_EQ(tree.size(), remaining);       // verify the size matches the remaining count
        CHECK(tree.height() <= height_limit);   // verify that height is within the AVL bound
    }
    
    // Verify all the records have been removed and tree is empty
    CHECK_EQ(tree.size(), std::size_t{0});      
    CHECK_EQ(tree.height(), std::size_t{0});    
}

// Test 10: reject a duplicate ID without changing the original record
TEST(bst_duplicate_id) {
    MemoryIndex tree;   // create an empty tree
    
    std::uint64_t id = 123;         // use the same id 
    std::string og_message  = "m";  // original cached text
    std::string new_message = "n";  // different text for duplicate

    // Insert the original record and reject the duplicate
    REQUIRE(tree.insert(MemoryRecord{id, og_message}));
    CHECK(!tree.insert(MemoryRecord{id, new_message}));
    CHECK_EQ(tree.size(), std:: size_t{1}); // verify that size is the same
    
    // Verify that the original record is unchanged
    const MemoryRecord* rec = tree.find(id);
    REQUIRE(rec != nullptr);
    CHECK_EQ(rec->id, id);
    CHECK_EQ(rec->text, og_message);
}

// Test 11: verify a right rotation fixes the LL insertion case
TEST(bst_avl_rotation_LL){
    MemoryIndex tree;   // create an empty tree

    // Define the ids and their original text
    std::uint64_t id_30 = 30;
    std::uint64_t id_20 = 20;
    std::uint64_t id_10 = 10;
    std::string message_30 = "m30";
    std::string message_20 = "m20";
    std::string message_10 = "m10";

    //Insert in descending order to trigger the LL case
    REQUIRE(tree.insert(MemoryRecord{id_30,message_30}));
    REQUIRE(tree.insert(MemoryRecord{id_20,message_20}));
    REQUIRE(tree.insert(MemoryRecord{id_10,message_10}));

    // Verify LL rotation preserves size and restores balance
    CHECK_EQ(tree.size(), std:: size_t{3});
    CHECK_EQ(tree.height(), std:: size_t{2});

    std::vector<std::uint64_t> ids; // store ids in order visited

    // Collect each record'd ID during in-order transversal
    tree.for_each_in_order([&](const MemoryRecord& rec) {
        ids.push_back(rec.id);  // append the current record's id
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{10,20,30})); // verify the sorted order
    
    // Verify every record has kept its original ID and text
    for(std::uint64_t id : {10,20,30}) {
        const MemoryRecord* rec = tree.find(id);        // lookup id
        REQUIRE(rec != nullptr);                        // stop if record is missing
        CHECK_EQ(rec->id, id);                          // verify the stored id
        CHECK_EQ(rec->text, "m" + std::to_string(id));  // verify the original text
    } 

}

// Test 12: verify a left-right double rotation fixes the LR insertion case
TEST(bst_avl_rotation_LR){
    MemoryIndex tree;   // create an empty tree

    // Define the ids and their original text
    std::uint64_t id_30 = 30;
    std::uint64_t id_20 = 20;
    std::uint64_t id_10 = 10;
    std::string message_30 = "m30";
    std::string message_20 = "m20";
    std::string message_10 = "m10";

    //Insert in 30, 10, 20 to trigger the LR case
    REQUIRE(tree.insert(MemoryRecord{id_30,message_30}));
    REQUIRE(tree.insert(MemoryRecord{id_10,message_10}));
    REQUIRE(tree.insert(MemoryRecord{id_20,message_20}));

    // Verify LR rotation preserves size and restores balance
    CHECK_EQ(tree.size(), std:: size_t{3});
    CHECK_EQ(tree.height(), std:: size_t{2});

    std::vector<std::uint64_t> ids; // store ids in order visited

    // Collect each record'd ID during in-order transversal
    tree.for_each_in_order([&](const MemoryRecord& rec) {
        ids.push_back(rec.id);  // append the current record's id
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{10,20,30})); // verify the sorted order
    
    // Verify every record has kept its original ID and text
    for(std::uint64_t id : {10,20,30}) {
        const MemoryRecord* rec = tree.find(id);        // lookup id
        REQUIRE(rec != nullptr);                        // stop if record is missing
        CHECK_EQ(rec->id, id);                          // verify the stored id
        CHECK_EQ(rec->text, "m" + std::to_string(id));  // verify the original text
    } 

}

// Test 13: verify a left rotation fixes the RR insertion case
TEST(bst_avl_rotation_RR){
    MemoryIndex tree;   // create an empty tree

    // Define the ids and their original text
    std::uint64_t id_30 = 30;
    std::uint64_t id_20 = 20;
    std::uint64_t id_10 = 10;
    std::string message_30 = "m30";
    std::string message_20 = "m20";
    std::string message_10 = "m10";

    //Insert in ascending order to trigger the RR case
    REQUIRE(tree.insert(MemoryRecord{id_10,message_10}));
    REQUIRE(tree.insert(MemoryRecord{id_20,message_20}));
    REQUIRE(tree.insert(MemoryRecord{id_30,message_30}));

    // Verify RR rotation preserves size and restores balance
    CHECK_EQ(tree.size(), std:: size_t{3});
    CHECK_EQ(tree.height(), std:: size_t{2});

    std::vector<std::uint64_t> ids; // store ids in order visited

    // Collect each record'd ID during in-order transversal
    tree.for_each_in_order([&](const MemoryRecord& rec) {
        ids.push_back(rec.id);  // append the current record's id
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{10,20,30})); // verify the sorted order
    
    // Verify every record has kept its original ID and text
    for(std::uint64_t id : {10,20,30}) {
        const MemoryRecord* rec = tree.find(id);        // lookup id
        REQUIRE(rec != nullptr);                        // stop if record is missing
        CHECK_EQ(rec->id, id);                          // verify the stored id
        CHECK_EQ(rec->text, "m" + std::to_string(id));  // verify the original text
    } 

}

// Test 14: verify a right-left double rotation fixes the RL insertion case
TEST(bst_avl_rotation_RL){
    MemoryIndex tree;   // create an empty tree

    // Define the ids and their original text
    std::uint64_t id_30 = 30;
    std::uint64_t id_20 = 20;
    std::uint64_t id_10 = 10;
    std::string message_30 = "m30";
    std::string message_20 = "m20";
    std::string message_10 = "m10";

    //Insert in 10, 30, 20 to trigger the RL case
    REQUIRE(tree.insert(MemoryRecord{id_10,message_10}));
    REQUIRE(tree.insert(MemoryRecord{id_30,message_30}));
    REQUIRE(tree.insert(MemoryRecord{id_20,message_20}));

    // Verify RL rotation preserves size and restores balance
    CHECK_EQ(tree.size(), std:: size_t{3});
    CHECK_EQ(tree.height(), std:: size_t{2});

    std::vector<std::uint64_t> ids; // store ids in order visited

    // Collect each record'd ID during in-order transversal
    tree.for_each_in_order([&](const MemoryRecord& rec) {
        ids.push_back(rec.id);  // append the current record's id
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{10,20,30})); // verify the sorted order
    
    // Verify every record has kept its original ID and text
    for(std::uint64_t id : {10,20,30}) {
        const MemoryRecord* rec = tree.find(id);        // lookup id
        REQUIRE(rec != nullptr);                        // stop if record is missing
        CHECK_EQ(rec->id, id);                          // verify the stored id
        CHECK_EQ(rec->text, "m" + std::to_string(id));  // verify the original text
    } 

}

// Test 15: verify every message is retained when the token total fits
TEST(ctx_everything_fits) {
    // Create a message with a total of 30 tokens
    std::vector <ContextItem> items {
        {Role::User, 10, false},
        {Role::Assistant, 20, false}
    };

    ContextPlan plan = select_context(items, 30, 0); // budget matches total

    // Verify no messages were left behind or denied
    CHECK_EQ(plan.keep, (std::vector<std::size_t>{0,1}));
    CHECK_EQ(plan.total_tokens, std::size_t{30});
    CHECK(!plan.over_budget); // verify retained tokens fit the budget
}

// Test 16: verify an empty policy chain denies request by default
TEST(pol_empty_chain_denies) {
    PolicyChain chain; // create an empty policy chain
    CHECK_EQ(chain.size(), std::size_t{0}); // ensure its empty
    
    CommandRequest req; // create a command request
    req.program = "ls"; // choose a program to evaluate

    Decision decision = chain.evaluate(req); // evaluate with no policies

    // Verify that the chain reports a denial
    CHECK(decision.kind == Decision::Kind::Deny);
    CHECK_EQ(decision.policy, std::string("chain"));
    CHECK(!decision.reason.empty());
}

// Test 17: verify that duplicate skill names are rejected without increasing the count
TEST(graph_duplicate_node) {
    DepGraph graph; // create an empty graph

    // Add the skill once and expect a rejected duplicate
    REQUIRE(graph.add_node("read-csv"));
    CHECK(!graph.add_node("read-csv"));

    // Verify that the graph only has one skill
    CHECK_EQ(graph.node_count(), std::size_t{1});
    CHECK(graph.has_node("read-csv"));
}

// Test 18: verify that DFS reports unknown roots and missing requirements
TEST(graph_unknown_root_missing_requirement) {
    DepGraph graph;                 // create a new empty graph
    std::vector<std::string> order; // store loading order
    std::string error;              // store the error

    // Reject an unknown starting skill
    CHECK(!graph.order_from("unknown", &order, &error));
    CHECK_EQ(error, std::string("unknown: unknown"));

    // Register a skill that requires a skill not registered
    REQUIRE(graph.add_node("report"));
    REQUIRE(graph.add_edge("report", "missing"));

    // Verify that the missing requirement is reported with the exact reason
    CHECK(!graph.order_from("report", &order, &error));
    CHECK_EQ(error, std::string("missing: missing (required by report)"));
}

// Test 19: verify the BFS ordering and protection against cycles
TEST(graph_dependents_order_and_cycle) {
    DepGraph graph;     // create an empty
    
    // Add the expected result
    std::vector<std::string> expected{"export", "table", "report"};

    // Register all four skills
    REQUIRE(graph.add_node("report"));
    REQUIRE(graph.add_node("table"));
    REQUIRE(graph.add_node("numbers"));
    REQUIRE(graph.add_node("export"));

    // Connect the skills to their requirements
    REQUIRE(graph.add_edge("report", "table"));
    REQUIRE(graph.add_edge("table", "numbers"));
    REQUIRE(graph.add_edge("export", "numbers"));

    // Verify BFS order with alphabetical ordering at every level
    CHECK_EQ(graph.dependents("numbers"), expected);

    // Create a cycle and verify that the result stays the same
    REQUIRE(graph.add_edge("numbers", "report"));
    CHECK_EQ(graph.dependents("numbers"), expected);
}

// Test 20: verify empty heap operations throw
TEST(heap_empty_operations_throw) {
    MinHeap<int> heap; // create an empty heap

    CHECK_THROWS(heap.top(), std::out_of_range); // no root exists to read
    CHECK_THROWS(heap.pop(), std::out_of_range); // no root exists to remove
}

// Test 21: verify top_k handles zero and oversized requests
TEST(heap_top_k_edge_cases) {
    std::vector<int> items{4, 1, 7};

    CHECK(top_k(items, 0).empty()); // zero requested means no results

    // An oversized request returns every item largest first
    CHECK_EQ(top_k(items, 10), (std::vector<int>{7, 4, 1}));
}

// Test 22: verify caches with zero and one-entry capacities
TEST(lru_zero_and_one_capacity) {
    LruCache<int, int> zero(0);
    zero.put(1, 10); // attempt to store an entry without capacity

    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get(1) == nullptr); // nothing should have been stored

    LruCache<int, int> one(1);
    one.put(1, 10);
    one.put(2, 20); // the second key must evict the first

    // Verify that the newer entry replaced the original
    CHECK_EQ(one.size(), std::size_t{1});
    CHECK(!one.contains(1));
    CHECK(one.contains(2));
    CHECK_EQ(one.stats().evictions, std::size_t{1});
}

// Test 23: verify protected messages survive an insufficient budget
TEST(ctx_protected_messages_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},    // protected by role
        {Role::Tool, 10, true},       // protected because pinned
        {Role::User, 10, false},      // removable
        {Role::Assistant, 10, false}  // protected as the newest message
    };

    ContextPlan plan = select_context(items, 20, 1);

    // Keep all protected messages even when their total exceeds the budget
    CHECK_EQ(plan.keep, (std::vector<std::size_t>{0, 1, 3}));
    CHECK_EQ(plan.total_tokens, std::size_t{30});
    CHECK(plan.over_budget);
}

// Test 24: verify individual allowlist, pattern, and confirmation decisions
TEST(pol_individual_decisions) {
    CommandRequest req;
    AllowlistPolicy allowlist({"git"});
    ConfirmPolicy confirmation({"git"});
    ArgumentPatternPolicy patterns({";"});

    // Listed programs are allowed and need confirmation
    req.program = "git";
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(confirmation.evaluate(req).kind == Decision::Kind::Ask);

    // Unlisted programs are denied by the allowlist but need no confirmation
    req.program = "echo";
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Deny);
    CHECK(confirmation.evaluate(req).kind == Decision::Kind::Allow);

    // Check command text with and without a forbidden pattern
    req.args = {"hello"};
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Allow);

    req.args = {"hello; goodbye"};
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Deny);
}

// Test 25: verify updating a cached key preserves size and refreshes its recency
TEST(lru_update_and_statistics) {
    LruCache<std::string, int> cache(2);
    cache.put("a", 1);
    cache.put("b", 2);

    // Updating "a" should move it to the front without changing any stats
    cache.put("a", 10);
    CHECK_EQ(cache.size(), std::size_t{2});
    CHECK_EQ(cache.keys_mru_to_lru(),
             (std::vector<std::string>{"a", "b"}));
    CHECK_EQ(cache.stats().hits, std::size_t{0});
    CHECK_EQ(cache.stats().misses, std::size_t{0});
    CHECK_EQ(cache.stats().evictions, std::size_t{0});

    // Verify the updated value and count a hit and miss
    const int* value = cache.get("a");
    REQUIRE(value != nullptr);
    CHECK_EQ(*value, 10);
    CHECK(cache.get("missing") == nullptr);

    cache.put("c", 3); // evict "b" because "a" was used most recently
    CHECK(!cache.contains("b"));
    CHECK_EQ(cache.stats().hits, std::size_t{1});
    CHECK_EQ(cache.stats().misses, std::size_t{1});
    CHECK_EQ(cache.stats().evictions, std::size_t{1});
}

// Test 26: verify erasing the head, middle, and tail preserves list order
TEST(lru_erase_positions) {
    LruCache<int, int> cache(4);
    cache.put(1, 10);
    cache.put(2, 20);
    cache.put(3, 30);
    cache.put(4, 40); // current order is 4, 3, 2, 1

    REQUIRE(cache.erase(4)); // remove the head
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{3, 2, 1}));

    REQUIRE(cache.erase(2)); // remove the middle
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{3, 1}));

    REQUIRE(cache.erase(1)); // remove the tail
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{3}));

    REQUIRE(cache.erase(3)); // remove the only remaining node
    CHECK(cache.keys_mru_to_lru().empty());
    CHECK_EQ(cache.size(), std::size_t{0});
    CHECK(!cache.erase(99)); // missing keys return false
    CHECK_EQ(cache.stats().evictions, std::size_t{0}); // erasing isn't eviction
}

// Test 27: verify DFS reports a skill requiring itself
TEST(graph_self_loop) {
    DepGraph graph;
    REQUIRE(graph.add_node("a"));
    REQUIRE(graph.add_edge("a", "a")); // create a self-loop

    std::vector<std::string> order;
    std::string error;

    CHECK(!graph.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> a"));
}

// Test 28: verify dependency order and the exact three-node cycle message
TEST(graph_three_node_chain_and_cycle) {
    DepGraph graph;
    REQUIRE(graph.add_node("a"));
    REQUIRE(graph.add_node("b"));
    REQUIRE(graph.add_node("c"));
    REQUIRE(graph.add_edge("a", "b"));
    REQUIRE(graph.add_edge("b", "c"));

    std::vector<std::string> order;
    std::string error;

    // A chain should load its deepest requirement first
    REQUIRE(graph.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"c", "b", "a"}));

    // Connect the last skill back to the first
    REQUIRE(graph.add_edge("c", "a"));
    CHECK(!graph.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> b -> c -> a"));
}

// Test 29: verify the repeated document and query words count only once
TEST(index_repeated_words) {
    SkillIndex index;
    index.add(0, "csv csv report");
    index.add(1, "csv table");
    index.add(2, "table");

    // Repeated words must not duplicate document IDs in a posting list
    const auto* ids = index.postings("csv");
    REQUIRE(ids != nullptr);
    CHECK_EQ(*ids, (std::vector<std::size_t>{0, 1}));
    CHECK_EQ(index.word_count(), std::size_t{3});

    // Repeated query words must not inflate a document's score
    CHECK_EQ(index.search("csv csv table", 3),
             (std::vector<std::size_t>{1, 0, 2}));
}

// Test 30: Verify a nested chain preserves the denying policy's decision
TEST(pol_nested_chain_denies) {
    auto inner = std::make_unique<PolicyChain>(); // create the inner chain
    REQUIRE(inner->add(
        std::make_unique<FixedPolicy>(Decision::Kind::Deny, "inner-deny")));

    PolicyChain outer; // create the outer chain
    REQUIRE(outer.add(
        std::make_unique<FixedPolicy>(Decision::Kind::Allow, "outer-allow")));
    REQUIRE(outer.add(std::move(inner))); // Transfer the inner chain to the outer chain

    CommandRequest req;
    req.program = "ls"; // create a command to evaluate
    Decision decision = outer.evaluate(req);

    // Preserve the original denial through both chains
    CHECK(decision.kind == Decision::Kind::Deny);
    CHECK_EQ(decision.policy, std::string("inner-deny"));
    CHECK_EQ(decision.reason, std::string("fixed deny"));
}

//=======================================================================================================
// Measurement Tests
//=======================================================================================================

// Heap Measurement: Compare top_k with a full sort on 100000 random numbers
TEST(heap_performance_comparison) {
    constexpr std::size_t item_count = 100000;
    constexpr std::size_t k = 10;

    std::mt19937 generator(309);
    std::uniform_int_distribution<int> distribution(-100000, 100000);
    std::vector<int> items;
    items.reserve(item_count);

    // Generate identical inputs before timing
    for (std::size_t i = 0; i < item_count; ++i) {
        items.push_back(distribution(generator));
    }
    auto sorted = items;

    // Measure selecting the ten largest items with the heap
    auto start = std::chrono::steady_clock::now();
    auto actual = top_k(items, k);
    auto finish = std::chrono::steady_clock::now();
    double heap_ms =
        std::chrono::duration<double, std::milli>(finish - start).count();

    // Measure sorting every item in descending order
    start = std::chrono::steady_clock::now();
    std::sort(sorted.begin(), sorted.end(), std::greater<int>{});
    finish = std::chrono::steady_clock::now();
    double sort_ms =
        std::chrono::duration<double, std::milli>(finish - start).count();

    // Verify both methods selected exactly the same values
    sorted.resize(k);
    CHECK_EQ(actual, sorted);

    std::cout << "[measurement] heap n=" << item_count
              << " k=" << k
              << " top_k_ms=" << heap_ms
              << " full_sort_ms=" << sort_ms << '\n';
}

// Tree Measurement: Compare plain BST and AVL heights and timings, then measure AVL removals
TEST(bst_performance_comparison) {
    // Test-only nodes for an unbalanced comparison tree
    struct PlainNode {
        MemoryRecord rec;
        std::size_t left;
        std::size_t right;
    };

    const std::size_t none = std::numeric_limits<std::size_t>::max();
    std::mt19937 generator(309);

    // Run both required 1000-node cases and the 10000-node bonus workload
    for (std::size_t count : {std::size_t{1000}, std::size_t{10000}}) {
        for (bool shuffle_input : {false, true}) {
            std::vector<std::uint64_t> ids;

            // Prepare the insertion order outside the measured section
            for (std::uint64_t id = 1; id <= count; ++id) {
                ids.push_back(id);
            }
            if (shuffle_input) {
                std::shuffle(ids.begin(), ids.end(), generator);
            }

            std::vector<PlainNode> plain;
            plain.reserve(count);
            std::size_t plain_height = 0;

            // Insert the records without performing any balancing
            auto start = std::chrono::steady_clock::now();
            for (std::uint64_t id : ids) {
                std::size_t current = 0;
                std::size_t parent = none;
                std::size_t depth = 1;
                bool go_left = false;

                // Find an empty child position in the plain BST
                while (current != none && !plain.empty()) {
                    parent = current;
                    go_left = id < plain[current].rec.id;
                    current = go_left ? plain[current].left : plain[current].right;
                    ++depth;
                }

                std::size_t index = plain.size();
                plain.push_back({MemoryRecord{id, "m" + std::to_string(id)},
                                 none, none});

                // Connect the new node to its parent
                if (parent != none) {
                    if (go_left) {
                        plain[parent].left = index;
                    } else {
                        plain[parent].right = index;
                    }
                }

                plain_height = std::max(plain_height, depth);
            }
            auto finish = std::chrono::steady_clock::now();
            double plain_ms =
                std::chrono::duration<double, std::milli>(finish - start).count();

            MemoryIndex avl;

            // Insert the same records into the project AVL
            start = std::chrono::steady_clock::now();
            for (std::uint64_t id : ids) {
                REQUIRE(avl.insert({id, "m" + std::to_string(id)}));
            }
            finish = std::chrono::steady_clock::now();
            double avl_ms =
                std::chrono::duration<double, std::milli>(finish - start).count();

            CHECK_EQ(plain.size(), count);
            CHECK_EQ(avl.size(), count);

            const auto height_limit = static_cast<std::size_t>(
                std::ceil(1.45 * std::log2(count + 2)));
            CHECK(avl.height() <= height_limit);

            // Sequential insertion must produce a plain BST chain
            if (!shuffle_input) {
                CHECK_EQ(plain_height, count);
            }

            // Verify both trees contain every original record
            for (std::uint64_t id = 1; id <= count; ++id) {
                const MemoryRecord* rec = avl.find(id);
                REQUIRE(rec != nullptr);
                CHECK_EQ(rec->text, "m" + std::to_string(id));

                std::size_t current = 0;
                while (current != none && plain[current].rec.id != id) {
                    current = id < plain[current].rec.id
                        ? plain[current].left : plain[current].right;
                }
                REQUIRE(current != none);
                CHECK_EQ(plain[current].rec.text, "m" + std::to_string(id));
            }

            std::cout << "[measurement] tree n=" << count
                      << " order=" << (shuffle_input ? "shuffled" : "sequential")
                      << " plain_height=" << plain_height
                      << " avl_height=" << avl.height()
                      << " plain_insert_ms=" << plain_ms
                      << " avl_insert_ms=" << avl_ms << '\n';

            // Measure random removals from the large AVL workload
            if (count == 10000) {
                std::shuffle(ids.begin(), ids.end(), generator);
                const std::size_t remove_count = count / 2;

                start = std::chrono::steady_clock::now();
                for (std::size_t i = 0; i < remove_count; ++i) {
                    REQUIRE(avl.remove(ids[i]));
                }
                finish = std::chrono::steady_clock::now();
                double remove_ms =
                    std::chrono::duration<double, std::milli>(finish - start).count();

                CHECK_EQ(avl.size(), count - remove_count);
                const auto remaining_limit = static_cast<std::size_t>(
                    std::ceil(1.45 * std::log2(avl.size() + 2)));
                CHECK(avl.height() <= remaining_limit);

                // Check absent records and every remaining record
                for (std::size_t i = 0; i < ids.size(); ++i) {
                    const MemoryRecord* rec = avl.find(ids[i]);
                    if (i < remove_count) {
                        CHECK(rec == nullptr);
                    } else {
                        REQUIRE(rec != nullptr);
                        CHECK_EQ(rec->text, "m" + std::to_string(ids[i]));
                    }
                }

                std::cout << "[measurement] AVL removals=" << remove_count
                          << " starting_order="
                          << (shuffle_input ? "shuffled" : "sequential")
                          << " remove_ms=" << remove_ms
                          << " remaining_height=" << avl.height() << '\n';
            }
        }
    }
}

// Skill Measurements: Compare indexed and linear search at the required document counts
TEST(index_performance_comparison) {
    constexpr std::size_t repeats = 10;
    const std::vector<std::string> queries{
        "csv numbers", "group3 table", "missingword"
    };

    for (std::size_t count : {std::size_t{100}, std::size_t{1000},
                              std::size_t{5000}}) {
        SkillIndex index;
        std::vector<std::string> docs;
        docs.reserve(count);

        // Generate documents and build the index before timing
        for (std::size_t id = 0; id < count; ++id) {
            std::string text = id % 2 == 0
                ? "csv report numbers "
                : "table format numbers ";
            text += "group" + std::to_string(id % 20);

            docs.push_back(text);
            index.add(id, text);
        }

        // Verify ranking against the provided linear baseline
        for (const std::string& query : queries) {
            CHECK_EQ(index.search(query, 10), linear_search(docs, query, 10));
        }

        std::size_t index_checksum = 0;
        std::size_t linear_checksum = 0;

        // Measure repeated indexed searches
        auto start = std::chrono::steady_clock::now();
        for (std::size_t repeat = 0; repeat < repeats; ++repeat) {
            for (const std::string& query : queries) {
                auto result = index.search(query, 10);
                index_checksum += result.size();
                for (std::size_t id : result) {
                    index_checksum += id;
                }
            }
        }
        auto finish = std::chrono::steady_clock::now();
        double index_ms =
            std::chrono::duration<double, std::milli>(finish - start).count();

        // Measure the same queries with linear search
        start = std::chrono::steady_clock::now();
        for (std::size_t repeat = 0; repeat < repeats; ++repeat) {
            for (const std::string& query : queries) {
                auto result = linear_search(docs, query, 10);
                linear_checksum += result.size();
                for (std::size_t id : result) {
                    linear_checksum += id;
                }
            }
        }
        finish = std::chrono::steady_clock::now();
        double linear_ms =
            std::chrono::duration<double, std::milli>(finish - start).count();

        CHECK_EQ(index_checksum, linear_checksum); // Consume the timed results
        const double query_count = static_cast<double>(repeats * queries.size());

        std::cout << "[measurement] index documents=" << count
                  << " queries=" << query_count
                  << " indexed_ms_per_query=" << index_ms / query_count
                  << " linear_ms_per_query=" << linear_ms / query_count << '\n';
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
