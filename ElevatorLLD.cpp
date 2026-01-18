#include <thread>
#include <mutex>
#include <condition_variable>
#include <set>
#include <algorithm>
#include <iostream>

using namespace std;

// -----------------------------------------------------------
// ENUMS & REQUEST STRUCT
// -----------------------------------------------------------
enum class Direction { UP, DOWN, IDLE };
enum class DoorState  { OPEN, CLOSED };

struct Request {
    int floor;
    Direction direction;
    Request(int f, Direction d) : floor(f), direction(d) {}
};

// -----------------------------------------------------------
// ELEVATOR CLASS
// -----------------------------------------------------------
class Elevator {
private:
    int id;
    int currentFloor;
    Direction direction;
    DoorState doorState;

    // External request queues
    set<int> upRequests;
    set<int, greater<int>> downRequests;

    // Internal HIGH PRIORITY queues
    set<int> internalUpRequests;
    set<int, greater<int>> internalDownRequests;

    bool running;
    mutex mtx;
    condition_variable cv;

public:
    Elevator(int id)
        : id(id),
          currentFloor(0),
          direction(Direction::IDLE),
          doorState(DoorState::CLOSED),
          running(true) {}

    int getId() { return id; }
    int getCurrentFloor() { return currentFloor; }
    Direction getDirection() { return direction; }
    bool isIdle() { return direction == Direction::IDLE; }

    // Add internal or external requests (internal = high priority)
    void addRequest(int floor, bool isInternal) {
        lock_guard<mutex> lock(mtx);

        if (isInternal) {
            if (floor > currentFloor) internalUpRequests.insert(floor);
            else if (floor < currentFloor) internalDownRequests.insert(floor);
            else doorState = DoorState::OPEN;
        } else {
            if (floor > currentFloor) upRequests.insert(floor);
            else if (floor < currentFloor) downRequests.insert(floor);
            else doorState = DoorState::OPEN;
        }

        cv.notify_one();
    }

    // Move elevator to target floor with simulation
    void moveTo(int floor) {
        while (currentFloor != floor) {
            this_thread::sleep_for(chrono::milliseconds(500));

            if (currentFloor < floor) currentFloor++;
            else if (currentFloor > floor) currentFloor--;

            cout << "[Elevator " << id << "] at floor " << currentFloor << endl;
        }

        // Door operations
        doorState = DoorState::OPEN;
        cout << "[Elevator " << id << "] Door OPEN\n";
        this_thread::sleep_for(chrono::seconds(1));
        doorState = DoorState::CLOSED;
        cout << "[Elevator " << id << "] Door CLOSED\n";
    }

    // Main request processing loop
    void processRequests() {
        while (running) {
            unique_lock<mutex> lock(mtx);

            cv.wait(lock, [&]() {
                return !internalUpRequests.empty() || !internalDownRequests.empty()
                       || !upRequests.empty() || !downRequests.empty()
                       || !running;
            });

            if (!running) break;

            // Determine direction if idle
            if (direction == Direction::IDLE) {
                if (!internalUpRequests.empty() || !upRequests.empty())
                    direction = Direction::UP;
                else if (!internalDownRequests.empty() || !downRequests.empty())
                    direction = Direction::DOWN;
            }

            int target = -1;

            // PRIORITY SCHEDULING
            if (direction == Direction::UP) {

                // 1. Internal UP
                if (!internalUpRequests.empty()) {
                    target = *internalUpRequests.begin();
                    internalUpRequests.erase(internalUpRequests.begin());
                }
                // 2. Internal DOWN (direction switch)
                else if (!internalDownRequests.empty()) {
                    direction = Direction::DOWN;
                    target = *internalDownRequests.begin();
                    internalDownRequests.erase(internalDownRequests.begin());
                }
                // 3. External UP
                else if (!upRequests.empty()) {
                    target = *upRequests.begin();
                    upRequests.erase(upRequests.begin());
                }
                // 4. External DOWN (direction switch)
                else if (!downRequests.empty()) {
                    direction = Direction::DOWN;
                    target = *downRequests.begin();
                    downRequests.erase(downRequests.begin());
                }
            }
            else if (direction == Direction::DOWN) {

                // 1. Internal DOWN
                if (!internalDownRequests.empty()) {
                    target = *internalDownRequests.begin();
                    internalDownRequests.erase(internalDownRequests.begin());
                }
                // 2. Internal UP (switch direction)
                else if (!internalUpRequests.empty()) {
                    direction = Direction::UP;
                    target = *internalUpRequests.begin();
                    internalUpRequests.erase(internalUpRequests.begin());
                }
                // 3. External DOWN
                else if (!downRequests.empty()) {
                    target = *downRequests.begin();
                    downRequests.erase(downRequests.begin());
                }
                // 4. External UP (switch)
                else if (!upRequests.empty()) {
                    direction = Direction::UP;
                    target = *upRequests.begin();
                    upRequests.erase(upRequests.begin());
                }
            }

            // No tasks → go idle
            if (target == -1) {
                direction = Direction::IDLE;
                continue;
            }

            lock.unlock();
            moveTo(target);
            lock.lock();

            // If all queues empty → idle
            if (internalUpRequests.empty() && internalDownRequests.empty()
                && upRequests.empty() && downRequests.empty())
            {
                direction = Direction::IDLE;
            }
        }
    }

    void stop() {
        lock_guard<mutex> lock(mtx);
        running = false;
        cv.notify_all();
    }
};

// -----------------------------------------------------------
// SCHEDULER FOR EXTERNAL REQUESTS
// -----------------------------------------------------------
class Scheduler {
public:
    Elevator* selectBestElevator(vector<Elevator*>& elevators, const Request& req) {
        Elevator* best = nullptr;
        int minDist = INT_MAX;

        for (auto e : elevators) {
            int dist = abs(e->getCurrentFloor() - req.floor);

            // Idle elevator always preferred
            if (e->isIdle())
                return e;

            // If elevator moving toward floor in same direction
            if (e->getDirection() == req.direction) {
                if ((req.direction == Direction::UP && e->getCurrentFloor() <= req.floor) ||
                    (req.direction == Direction::DOWN && e->getCurrentFloor() >= req.floor))
                {
                    if (dist < minDist) {
                        minDist = dist;
                        best = e;
                    }
                }
            }
        }

        return best ? best : elevators[0]; // fallback
    }
};

// -----------------------------------------------------------
// CONTROLLER
// -----------------------------------------------------------
class ElevatorController {
private:
    vector<Elevator*> elevators;
    vector<thread> threads;
    Scheduler scheduler;

public:
    ElevatorController(int n) {
        for (int i = 0; i < n; i++) {
            Elevator* e = new Elevator(i);
            elevators.push_back(e);
            threads.emplace_back(&Elevator::processRequests, e);
        }
    }

    ~ElevatorController() {
        for (auto e : elevators) e->stop();
        for (auto& t : threads)
            if (t.joinable()) t.join();
    }

    void handleExternalRequest(int floor, Direction dir) {
        Request req(floor, dir);
        Elevator* selected = scheduler.selectBestElevator(elevators, req);

        cout << "Dispatching Elevator " << selected->getId()
             << " to floor " << floor
             << " (External Request)\n";

        selected->addRequest(floor, false);  // external
    }

    void handleInternalRequest(int elevatorId, int floor) {
        cout << "[Elevator " << elevatorId
             << "] Internal request for floor " << floor << endl;

        elevators[elevatorId]->addRequest(floor, true); // internal = priority
    }
};

// -----------------------------------------------------------
// MAIN
// -----------------------------------------------------------
int main() {
    ElevatorController controller(3);

    // External requests
    controller.handleExternalRequest(5, Direction::UP);
    controller.handleExternalRequest(2, Direction::DOWN);
    controller.handleExternalRequest(8, Direction::UP);

    this_thread::sleep_for(chrono::seconds(5));

    // Internal HIGH PRIORITY requests
    controller.handleInternalRequest(0, 9);
    controller.handleInternalRequest(2, 0);

    this_thread::sleep_for(chrono::seconds(20));
}
