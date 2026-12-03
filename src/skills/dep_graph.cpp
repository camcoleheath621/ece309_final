// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <algorithm>        // provides std::find 
#include <unordered_set>    // provides the visited set
#include <utility>          // provides std::move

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

// Helper (order_from): visit dependent skill first and report any missing skills or cycles
bool DepGraph::dfs(
            const std::string& node,                        // current skill
            std::unordered_map<std::string, int>& color,    // color coordinator
            std::vector<std::string>& path,                 // cycle reporting
            std::vector<std::string>* out,                  // collect the loading order
            std::string* error) const {                     // store the error
    
            color[node] = 1;        // mark this as the active skill
            path.push_back(node);   // add it to the current dependency path

            // Visit requirements in the order that their edges were added
            for (const std::string& required : requirements(node)) {
                // Stop if skill does not exist
                if (!has_node(required)) {
                    *error = "missing: " + required + " (required by " + node + ")";
                    return false;
                }

                // Else, check the skills color (gray, white, and black)

                // Gray Requirement: skill is already on the actice path
                if (color[required] == 1) {
                    auto start = std::find(path.begin(), path.end(), required);   // Find where the cycle starts
                    *error = "cycle: "; // report the error

                    // Only include the part of that path that forms the cycle
                    for (auto it = start; it != path.end(); ++it) {
                        *error += *it + " -> ";
                    }

                    *error += required; // close the cycle with the repeated skill
                    return false;
                }

                // White Requirement: skill hasn't been processed
                if (color[required] == 0) {
                    // Pass dependency error back to the caller
                    if(!dfs(required, color, path, out, error)) {
                        return false;
                    }
                }

                // Black Requirement: already finished
            }

            // Finish the skill
            path.pop_back();        // remove the skill from the dependency path
            color[node] = 2;        // mark the skill finished 
            out->push_back(node);   // place the skill after its dependencies in the load order
            return true;            // report a successful visit
}

// Find the skill loading order and check for errors
bool DepGraph::order_from(
                        const std::string& root, 
                        std::vector<std::string>* out,
                        std::string* error) const {

    // Reject an unknown skill at the root
    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }

    out->clear(); // remove any previous loading order

    std::unordered_map<std::string, int> color; // start with all skills unvisited
    std::vector<std::string> path;              // track the active dependency path

    return dfs(root, color, path, out, error);  // start DFS and report its result
}

// Find the dependent skills on each level ordered by distance and alphabetically
std::vector<std::string> DepGraph::dependents(const std::string& name) const {

    std::unordered_set<std::string> visited;
    visited.insert(name);   // exclude the starting skill

    std::vector<std::string> current_level{name};   // start at distance 0
    std::vector<std::string> result;                // BFS order

    // Go down one distance level at a time
    while (!current_level.empty()) {
        std::vector<std::string> next_level; // collect the next levels skills

        // Lookup the dependets of each skill
        for (const std::string& skill : current_level) {
            auto it = required_by_.find(skill);

            // Process the list if it exist
            if (it != required_by_.end()) {
                for (const std::string& dependent : it->second) {
                    // add every dependent once
                    if (visited.find(dependent) == visited.end()) {
                        visited.insert(dependent);          // mark as discovered
                        next_level.push_back(dependent);    // queue it for the next level
                    }
                }
            }
        }

        // Append the distance level in alphabetical order
        std::sort(next_level.begin(), next_level.end());
        result.insert(result.end(), next_level.begin(), next_level.end());

        current_level = std:: move(next_level); // go to the next level
    }
    return result;  // in order of nearest dependent
}
