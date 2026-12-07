// C++20 coroutines: several tasks take turns on one thread.
// Each task counts the prime numbers up to a limit, a part of the range at
// a time. After each part it runs "co_await scheduler.yield()", which puts
// it back at the end of the queue and lets the next task run (round robin),
// so a long task does not keep the others waiting. The count is returned
// with co_return.
#include <algorithm>
#include <coroutine>
#include <deque>
#include <exception>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// A coroutine that the scheduler runs and that returns an int. It owns the
// coroutine and destroys it at the end; only movable, as a copy would
// destroy it twice.
class Task {
public:
    struct promise_type {
        int value = 0;

        Task get_return_object() { return Task(Handle::from_promise(*this)); }
        std::suspend_always initial_suspend() noexcept { return {}; }  // start when scheduled
        std::suspend_always final_suspend() noexcept { return {}; }    // keep the frame (and value) until ~Task
        void return_value(int v) noexcept { value = v; }               // co_return v;
        void unhandled_exception() { std::terminate(); }
    };
    using Handle = std::coroutine_handle<promise_type>;

    explicit Task(Handle h) : _handle(h) { }
    Task(Task &&other) noexcept : _handle(std::exchange(other._handle, {})) { }
    Task &operator=(Task &&) = delete;
    ~Task()
    {
        if (_handle) {
            _handle.destroy();
        }
    }

    Handle handle() const { return _handle; }
    bool done() const { return _handle.done(); }
    int result() const { return _handle.promise().value; }  // after done()

private:
    Handle _handle;
};

// Keeps the tasks that are ready to run and runs them one by one.
class Scheduler {
public:
    void spawn(const Task &task) { _ready.push_back(task.handle()); }

    // Runs the tasks until all of them are finished
    void run()
    {
        while (!_ready.empty()) {
            std::coroutine_handle<> h = _ready.front();
            _ready.pop_front();
            h.resume();  // runs the task to its next co_await (or its end)
        }
    }

    // co_await scheduler.yield(): stop here and go to the end of the queue
    auto yield()
    {
        struct Awaiter {
            Scheduler &scheduler;
            bool await_ready() const noexcept { return false; }  // always suspend
            void await_suspend(std::coroutine_handle<> h) { scheduler._ready.push_back(h); }
            void await_resume() const noexcept { }
        };
        return Awaiter{*this};
    }

private:
    std::deque<std::coroutine_handle<>> _ready;
};

static std::string turns;  // the name of the task that ran, turn by turn

static bool isPrime(int n)
{
    if (n < 2) {
        return false;
    }
    for (int d = 2; d * d <= n; d++) {
        if (n % d == 0) {
            return false;
        }
    }
    return true;
}

// Counts the primes in [1, limit], "chunk" numbers in each turn.
// The name is taken by value: a coroutine runs after the caller's line has
// ended, so a reference to a temporary would dangle.
Task countPrimes(Scheduler &scheduler, std::string name, int limit, int chunk)
{
    std::cout << name << ": started on thread " << std::this_thread::get_id() << "\n";
    int total = 0;
    for (int from = 1; from <= limit; from += chunk) {
        int to = std::min(from + chunk - 1, limit);
        int found = 0;
        for (int n = from; n <= to; n++) {
            found += isPrime(n);
        }
        total += found;
        std::cout << name << ": [" << from << ", " << to << "] " << found
                  << " primes (total " << total << ")\n";
        turns += name;
        co_await scheduler.yield();  // let the other tasks run
    }
    // Reached on the turn after the last part: the loop ends here
    std::cout << name << ": finished\n";
    co_return total;
}

int main()
{
    std::cout << "main: thread " << std::this_thread::get_id() << "\n";

    Scheduler scheduler;
    std::vector<Task> tasks;
    tasks.push_back(countPrimes(scheduler, "A", 10000, 1000));  // 10 turns
    tasks.push_back(countPrimes(scheduler, "B", 5000, 1000));   // 5 turns
    tasks.push_back(countPrimes(scheduler, "C", 8000, 1000));   // 8 turns
    for (const auto &task : tasks) {
        scheduler.spawn(task);
    }

    scheduler.run();  // returns when all tasks have finished

    // The number of primes up to 10000, 5000 and 80000
    const int expected[] = {1229, 669, 1007};
    bool ok = true;
    for (std::size_t i = 0; i < tasks.size(); i++) {
        std::cout << "result " << char('A' + i) << ": " << tasks[i].result() << "\n";
        ok = ok && tasks[i].done() && tasks[i].result() == expected[i];
    }

    std::cout << "turns: " << turns << "\n";
    return ok ? 0 : 1;
}
