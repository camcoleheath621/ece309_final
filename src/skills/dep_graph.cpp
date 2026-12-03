// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <algorithm> // Provides std::find

// Register a skill unless its name already exists
bool DepGraph::add_node(const std::string& name) {
    // Reject duplicates
    if (requires_.find(name) != requires_.end()) {
        return false;
    }

    //Else, register the skill
    requires_[name] = std::vector<std::string>{};
    return true;
}

// Add a requirement and its reverse connection
bool DepGraph::add_edge(const std::string& from, const std::string& to) {
   auto it = requires_.find(from);
   
   // Reject a source skill that isn't known
   if (it == requires_.end()) {
    return false;
   }

   auto& requirements = it->second; // access the sources requirement list

   // Reject an existing requirement
   if (std::find(requirements.begin(), requirements.end(), to) != requirements.end()) {
    return false;
   }

   // Store requirement and the reverse connection
   requirements.push_back(to);
   required_by_[to].push_back(from);
   return true;
}

// Check whether a skill is registered
bool DepGraph::has_node(const std::string& name) const {
    // If the skill is founds its registered
    if(requires_.find(name) != requires_.end()) {
        return true;
    }

    // Else, the skill isn't registered
    return false;
}
// Return the number of registered skills
std::size_t DepGraph::node_count() const noexcept {
    return requires_.size();
}

// Return a skills stored requirements or an empty list if not found
const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    
    static const std::vector<std::string> kNone; // create an empty vector
    
    auto it = requires_.find(name); // lookup the skill

    // Return stored requirements if skill exist
    if (it != requires_.end()) {
        return it->second;
    }

    // Else, it doesn't exist
    return kNone;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    // TODO: DFS with three colors (white / gray = on the current path /
    // black = finished). Spec §6.2 gives the exact error strings, and
    // Appendix D traces the diamond.
    // Clues:
    //  * Keep a vector<string> path of the gray nodes: push_back when a node
    //    turns gray, pop_back when it turns black. When an edge reaches a
    //    gray node x, the cycle is the part of path from x to the end, then
    //    x again. Check yourself with a>b, a>c, c>a: the answer is
    //    "cycle: a -> c -> a" (b is already finished and must not appear).
    //  * Append a node to *out when it turns BLACK (after its requirements),
    //    never when it turns gray.
    //  * Order of checks for each edge: missing node, then gray (cycle),
    //    then white (visit). Black: skip, that is not a cycle.
    //  * Separators are exactly " -> " (space, dash, greater-than, space).
    (void)root;
    (void)out;
    *error = "not implemented";
    return false;
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    // TODO: BFS over the reversed edges.
    // Clues:
    //  * Mark `name` itself as seen before you start, so a cycle can't add
    //    it to the result.
    //  * The order is by (distance, name). Easiest: sort each BFS level
    //    alphabetically before appending it. Sorting the whole result by
    //    name alone loses the nearest-first order.
    //  * std::queue<std::pair<std::string, int>> (node, distance) works, or
    //    process one level (a vector) at a time.
    (void)name;
    return {};
}
