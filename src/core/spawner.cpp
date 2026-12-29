#include "spawner.h"

#include <map>
#include <string>

namespace spawner {
namespace {

struct Job {
    Request request;
    Result result{State::Pending, {}};
};
std::map<Ticket, Job> jobs;
Ticket last;

}  // namespace

Ticket request(const Request& r) {
    jobs[++last] = {r, {State::Pending, {}}};
    return last;
}

Result take(Ticket ticket) {
    const auto it = jobs.find(ticket);
    if (it == jobs.end()) return {State::Failed, {}};
    const Result result = it->second.result;
    if (result.state != State::Pending) jobs.erase(it);
    return result;
}

void cancel(Ticket ticket) {
    const auto it = jobs.find(ticket);
    if (it == jobs.end()) return;
    if (it->second.result.state == State::Ready) game::releasePed(it->second.result.ped);
    jobs.erase(it);
}

void reset() {
    while (!jobs.empty()) cancel(jobs.begin()->first);
}

void update() {
    Ticket ticket = 0;
    Request wanted{};
    for (const auto& [id, job] : jobs)
        if (job.result.state == State::Pending) {
            ticket = id;
            wanted = job.request;
            break;
        }
    if (!ticket) return;

    const std::uint64_t start = game::milliseconds();
    game::PedHandle ped;
    const bool ok = game::spawnPed(wanted.at, wanted.heading, wanted.wealth, ped);  // yields: jobs may change
    const std::uint64_t took = game::milliseconds() - start;
    game::log(std::string("spawn ") + (ok ? "ok" : "FAILED") + " after " + std::to_string(took) + " ms");

    const auto it = jobs.find(ticket);
    if (it == jobs.end()) {  // cancelled while we waited
        if (ok) game::releasePed(ped);
        return;
    }
    it->second.result = {ok ? State::Ready : State::Failed, ped};
}

}  // namespace spawner
