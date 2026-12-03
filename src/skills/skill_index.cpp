// src/skills/skill_index.cpp — YOU IMPLEMENT. Spec §6.3.

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"
#include <utility> // Provides std::pair

// Index each word under this document ID
void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    // Add the document once to each of the words posting list
    for(const std::string& word : unique_tokens(text)) {
        postings_[word].push_back(doc_id);  // create/extend the words document list
    }
}

// Return a word's document list or nullptr if it is not indexed
const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    auto it = postings_.find(std::string(word));

    // Return the stored list when the word exists
    if (it != postings_.end()) {
        return &it->second;
    }

    return nullptr; // no documents contain this word
}

// Return the number of distinct indexed words
std::size_t SkillIndex::word_count() const noexcept {
    return postings_.size();
}

// Find the highest scoring documents
std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    
    if (k == 0) {
        return {};  // no results
    }

    std::unordered_map<std::size_t, std::size_t> scores; // document ID to match count

    // Count each distinct query word matches for each document
    for(const std::string& word : unique_tokens(query)) {
        const auto* ids = postings(word);   // get this words document list

        // Score only words that are indexed
        if (ids != nullptr) {
            for(std::size_t id : *ids) {
                ++scores[id];   // add one matching word to this documents score
            }
        }
    }

    // Collect the scores and document IDs for ranking
    std::vector<std::pair<std::size_t, std::size_t>> candidates;

    // Store each candidate as a score and then document the ID pair
    for (const auto& entry : scores) {
        candidates.push_back({entry.second, entry.first});
    }

    // Define which candidate is the worst
    auto less = [](const auto& a, const auto& b) {
        if (a.first != b.first) {
            return a.first < b.first;   // lower scores are worse
        }

        return a.second > b.second; // larger IDs lose when the scores are tied
    };

    auto best = top_k(candidates, k, less); // select the best candidates in order

    // Extract document IDs from the selected candidates
    std::vector<std::size_t> result;

    for (const auto& candidate : best) {
        result.push_back(candidate.second); // keepy only the document ID
    }

    return result;  // return the IDs from best to worst
}
