// src/policy/policies.cpp — YOU IMPLEMENT. Spec §5.2.

#include "policy/policies.h"

#include <utility>

// Store the program names that are allowed
AllowlistPolicy::AllowlistPolicy(const std::vector<std::string>& programs) {
    for(const std::string& program : programs) {
        programs_.insert(program);  // copy this name into the set
    }
}

// Only allow listed programs and deny everything else
Decision AllowlistPolicy::evaluate(const CommandRequest& req) {
    // Check whether the program is allowed
    if (programs_.find(req.program) != programs_.end()) {
        return Decision::allow("Program is on the allowlist", name());
    }

    // Else program is denied
    return Decision::deny("Program is not on the allowlist", name());
}

ArgumentPatternPolicy::ArgumentPatternPolicy(std::vector<std::string> patterns)
    : patterns_(std::move(patterns)) {}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {
    // TODO: search req.command_line() for each pattern.
    // Clue: std::string::find returns std::string::npos when it finds
    // nothing, NOT 0 or false. "if (line.find(p))" is true for almost
    // everything. Compare with npos.
    // Clue: skip empty patterns: every string "contains" the empty string.
    
    // Get the complete command
    std::string line = req.command_line();

    // Check for every forbidden pattern
    for (const std::string& pattern : patterns_) {
        
        // If not empty, deny a line that has a forbidden pattern
        if(!pattern.empty()) {
            
            if(line.find(pattern) != std::string::npos) {
                return Decision::deny("Command contains forbidden pattern: " + pattern, name());
            }
        }
    }

    // Else, no forbidden pattern was found
    return Decision::allow("No forbidden patterns detected", name());
}

ConfirmPolicy::ConfirmPolicy(const std::vector<std::string>& programs) {
    for(const std::string& program : programs) {
        programs_.insert(program);  // copy this name into the set
    }
}

Decision ConfirmPolicy::evaluate(const CommandRequest& req) {
    // Check whether the program requires confirmation
    if (programs_.find(req.program) != programs_.end()) {
        return Decision::ask("Program requires confirmation", name());
    }

    // Else program does not need confirmation
    return Decision::allow("Program does not require confirmation", name());
}

RateLimitPolicy::RateLimitPolicy(std::size_t max_commands, double window_seconds, const Clock& clock)
    : max_(max_commands), window_(window_seconds), clock_(clock) {}

Decision RateLimitPolicy::evaluate(const CommandRequest& req) {
    // TODO: drop timestamps that left the window, then decide.
    // Clues, in order:
    //  1. now = clock_.now_seconds().
    //  2. While the queue is NOT empty and its front timestamp has left the
    //     window, pop it. A timestamp s is still INSIDE when now - s < window_,
    //     so it has left when now - s >= window_ (exactly window_ seconds old
    //     counts as gone). Calling front() on an empty queue is undefined
    //     behavior (UBSan says "misaligned address"): check empty() first.
    //  3. If the queue already holds max_ timestamps: Deny, and do NOT push.
    //  4. Otherwise push(now) and Allow. Only allowed requests are recorded.
    
    (void)req;  // not needed
    double now = clock_.now_seconds(); // read the current time in seconds

    // Remove older timestamps that are not within the window
    while(!times_.empty() && now - times_.front() >= window_) {
        times_.pop();
    }

    // Deny if the allowed request count has reached its limit
    if (times_.size() >= max_) {
        return Decision::deny("Command rate limit reached", name());
    }

    // Else allow the request and record the time
    times_.push(now);
    return Decision::allow("Command is within the rate limit", name());
}

std::size_t RateLimitPolicy::tracked() const noexcept { return times_.size(); }
