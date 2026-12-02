// src/policy/policy_chain.cpp — YOU IMPLEMENT. Spec §5.3.

#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {
    // Reject a policy if its null
    if (child == nullptr) {
        return false;   // report the policy as rejected
    }

    // Else transfer its ownership to the chain
    children_.push_back(std::move(child));
    return true;    // report the policy as added
}

std::size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req) {
    // Deny if no configured policies are found
    if (children_.empty()) {
        return Decision::deny("No policies configured", name());
    }

    bool has_ask = false;   // track if an ask has been saved
    Decision first_ask;     // store the first ask

    // Evaluate policies in the order they arrived in
    for (const auto& child : children_) {
        Decision decision = child->evaluate(req);

        // Stop at the first deny
        if (decision.kind == Decision::Kind::Deny) {
            return decision;    // preserve reason and policy name
        }

        // Save only the first ask decision
        if(decision.kind == Decision::Kind::Ask && !has_ask) {
            first_ask = decision;   // preserve reason and policy name
            has_ask = true; // mark flag to prevent later triggering
        }
    }

    // Return first confirmation request
    if (has_ask) {
         return first_ask;   
    }

    return Decision::allow("All policies allowed the request", name());
}
