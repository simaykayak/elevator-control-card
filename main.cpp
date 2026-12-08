#include <iostream>
#include <iomanip>
#include <sstream>
#include <string>

constexpr int floorCount = 5;
constexpr int capacityKg = 630;
constexpr int floorTravelMs = 3000;
constexpr int doorTravelMs = 2000;
constexpr int doorHoldMs = 2000;
constexpr int watchdogLimitMs = 500;

enum class Direction { Down = -1, Idle = 0, Up = 1 };
enum class Door { Closed, Opening, Open, Closing };
enum class Motor { Stopped, Up, Down };

const char* name(Door door) {
    switch (door) {
        case Door::Closed: return "CLOSED";
        case Door::Opening: return "OPENING";
        case Door::Open: return "OPEN";
        case Door::Closing: return "CLOSING";
    }
    return "UNKNOWN";
}

const char* name(Motor motor) {
    switch (motor) {
        case Motor::Stopped: return "STOPPED";
        case Motor::Up: return "UP";
        case Motor::Down: return "DOWN";
    }
    return "UNKNOWN";
}

struct ElevatorState {
    int floor = 0;
    int target = -1;
    Direction direction = Direction::Idle;
    Direction segmentDirection = Direction::Idle;
    Door door = Door::Closed;
    Motor motor = Motor::Stopped;
    int segmentProgressMs = 0;
};

struct Sensors {
    int weightKg = 0;
    bool obstruction = false;
    bool emergencyStop = false;
    bool doorLockFault = false;
    bool positionFault = false;
    bool feedbackFault = false;
};

class ElevatorController {
public:
    void call(int floor) {
        if (floor < 0 || floor >= floorCount) {
            log("Invalid floor. Use 0 through 4.");
        } else if (alarmActive()) {
            log("Call rejected: SAFETY_LOCK.");
        } else if (requests_[floor]) {
            log("Request already pending: Floor " + std::to_string(floor));
        } else {
            requests_[floor] = true;
            log("Request accepted: Floor " + std::to_string(floor));
        }
    }

    void advance(int milliseconds, bool stallMain = false) {
        for (int elapsed = 0; elapsed < milliseconds; elapsed += 10) {
            now_ += 10;
            checkSafety();
            if (!stallMain) {
                if (now_ % 50 == 0) controlDoor();
                if (now_ % 100 == 0) {
                    lastMainUpdate_ = now_;
                    controlMotor();
                }
            }
            if (now_ % 1000 == 0) status();
        }
    }

    void setWeight(int kg) {
        sensors_.weightKg = kg;
        log("Weight: " + std::to_string(kg) + " kg");
        checkSafety();
    }

    void setObstruction(bool active) {
        sensors_.obstruction = active;
        log(active ? "Door obstruction present" : "Door obstruction cleared");
    }

    void setFault(const std::string& fault, bool active) {
        if (fault == "DOOR_LOCK") {
            sensors_.doorLockFault = active;
        } else if (fault == "POSITION") {
            sensors_.positionFault = active;
        } else if (fault == "MOTOR_FEEDBACK") {
            sensors_.feedbackFault = active;
        } else if (fault == "ESTOP") {
            sensors_.emergencyStop = active;
        } else {
            log("Unknown fault. Use DOOR_LOCK, POSITION, MOTOR_FEEDBACK or ESTOP.");
            return;
        }
        log((active ? "Injected: " : "Cleared input: ") + fault);
        checkSafety();
    }

    void reset() {
        if (!alarmActive()) {
            log("No latched fault.");
            return;
        }
        if (activeFault() || sensors_.weightKg > capacityKg ||
            now_ - lastMainUpdate_ > watchdogLimitMs) {
            log("Reset rejected: safety condition still active.");
            return;
        }
        faultCause_.clear();
        log("Safety latch reset. System: READY");
    }

    void status() const {
        printTime();
        std::cout << "Floor: " << state_.floor;
        if (state_.segmentDirection != Direction::Idle) {
            std::cout << " (between floors, "
                      << state_.segmentProgressMs << '/' << floorTravelMs << " ms)";
        }
        if (state_.target >= 0) std::cout << " | Target: " << state_.target;
        const char* systemStatus = "READY";
        if (alarmActive()) {
            systemStatus = "SAFETY_LOCK";
        } else if (sensors_.weightKg > capacityKg) {
            systemStatus = "OVERLOAD";
        }

        std::cout << " | Motor: " << name(state_.motor)
                  << " | Door: " << name(state_.door)
                  << " | Lock: " << (doorLocked() ? "ON" : "OFF")
                  << " | Load: " << sensors_.weightKg << " kg"
                  << " | System: " << systemStatus
                  << " | Alarm: " << (alarmActive() ? "ON" : "OFF");
        if (alarmActive()) std::cout << " (" << faultCause_ << ')';
        std::cout << '\n';
    }

private:
    ElevatorState state_;
    Sensors sensors_;
    bool requests_[floorCount] = {};
    long long now_ = 0;
    long long lastMainUpdate_ = 0;
    long long doorDeadline_ = 0;
    std::string faultCause_;

    void printTime() const {
        std::cout << '[' << std::setfill('0') << std::setw(4) << now_
                  << std::setfill(' ') << "ms] ";
    }

    void log(const std::string& message) const {
        printTime();
        std::cout << message << '\n';
    }

    bool alarmActive() const { return !faultCause_.empty(); }

    bool doorLocked() const {
        return state_.door == Door::Closed && !sensors_.doorLockFault;
    }

    int positionReading() const {
        return sensors_.positionFault ? -1 : state_.floor;
    }

    Motor motorFeedback() const {
        if (!sensors_.feedbackFault) {
            return state_.motor;
        }
        if (state_.motor == Motor::Stopped) {
            return Motor::Up;
        }
        return Motor::Stopped;
    }

    const char* activeFault() const {
        if (sensors_.emergencyStop) return "ESTOP";
        if (state_.door == Door::Closed && !doorLocked()) return "DOOR_LOCK";
        if (positionReading() < 0 || positionReading() >= floorCount) return "POSITION";
        if (motorFeedback() != state_.motor) return "MOTOR_FEEDBACK";
        if (state_.motor != Motor::Stopped && !doorLocked()) return "DOOR_INTERLOCK";
        if (state_.motor != Motor::Stopped && sensors_.weightKg > capacityKg) return "OVERLOAD";
        return nullptr;
    }

    void checkSafety() {
        if (alarmActive()) return;
        const char* fault = activeFault();
        if (!fault && now_ - lastMainUpdate_ > watchdogLimitMs) fault = "WATCHDOG";
        if (fault) {
            faultCause_ = fault;
            motorStop();
            log("FAULT: " + faultCause_ + " | System: SAFETY_LOCK | Alarm: ON");
        }
    }

    bool canMove() const {
        return !alarmActive() && doorLocked() && sensors_.weightKg <= capacityKg;
    }

    void startMotor(Motor command) {
        if (!canMove() || state_.motor != Motor::Stopped) return;
        state_.motor = command;
        log(std::string("Motor direction: ") + name(command));
    }

    void motorUp() { startMotor(Motor::Up); }
    void motorDown() { startMotor(Motor::Down); }

    void motorStop() {
        if (state_.motor == Motor::Stopped) return;
        state_.motor = Motor::Stopped;
        log("Motor stopped");
    }

    void openDoor() {
        state_.door = Door::Opening;
        doorDeadline_ = now_ + doorTravelMs;
        log("Door opening");
    }

    void controlDoor() {
        // Finish a door movement even if the motor has been safety-locked.
        if (state_.door == Door::Closing && sensors_.obstruction) {
            log("Obstruction detected: reopening door");
            openDoor();
            return;
        }
        if (now_ < doorDeadline_) return;

        if (state_.door == Door::Opening) {
            state_.door = Door::Open;
            doorDeadline_ = now_ + doorHoldMs;
            log("Door opened");
        } else if (state_.door == Door::Open && !sensors_.obstruction && !alarmActive()) {
            state_.door = Door::Closing;
            doorDeadline_ = now_ + doorTravelMs;
            log("Door closing");
        } else if (state_.door == Door::Closing) {
            state_.door = Door::Closed;
            log("Door closed");
        }
    }

    int nextInDirection(Direction direction) const {
        int step = static_cast<int>(direction);
        for (int floor = state_.floor + step; floor >= 0 && floor < floorCount; floor += step) {
            if (requests_[floor]) return floor;
        }
        return -1;
    }

    void chooseTarget() {
        if (state_.direction == Direction::Idle) {
            // From rest, choose the nearest request. Lower floors win ties.
            state_.target = -1;
            for (int floor = 0; floor < floorCount; ++floor) {
                if (requests_[floor] &&
                    (state_.target < 0 ||
                     distanceTo(floor) < distanceTo(state_.target))) {
                    state_.target = floor;
                }
            }
            if (state_.target >= 0) {
                state_.direction = state_.target > state_.floor ? Direction::Up : Direction::Down;
            }
            return;
        }
        state_.target = nextInDirection(state_.direction);
        if (state_.target >= 0) return;
        state_.direction = state_.direction == Direction::Up ? Direction::Down : Direction::Up;
        state_.target = nextInDirection(state_.direction);
        if (state_.target < 0) state_.direction = Direction::Idle;
    }

    int distanceTo(int floor) const {
        int distance = floor - state_.floor;
        if (distance < 0) {
            distance = -distance;
        }
        return distance;
    }

    void serveCurrentFloor() {
        motorStop();
        requests_[state_.floor] = false;
        state_.target = -1;
        log("Request served: Floor " + std::to_string(state_.floor));
        openDoor();
    }

    void controlMotor() {
        if (!canMove()) return;
        if (state_.segmentDirection != Direction::Idle && state_.motor != Motor::Stopped) {
            state_.segmentProgressMs += 100;
            if (state_.segmentProgressMs < floorTravelMs) return;

            state_.floor += static_cast<int>(state_.segmentDirection);
            state_.segmentProgressMs = 0;
            state_.segmentDirection = Direction::Idle;
            log("Current Floor: " + std::to_string(state_.floor));
        }
        if (state_.segmentDirection == Direction::Idle) {
            if (requests_[state_.floor]) {
                serveCurrentFloor();
                return;
            }
            chooseTarget();
            if (state_.target < 0) {
                motorStop();
                return;
            }
            state_.segmentDirection = state_.direction;
        }

        // If a fault stopped the car between floors, resume that segment first.
        if (state_.segmentDirection == Direction::Up) motorUp();
        else motorDown();
    }
};

void showHelp() {
    std::cout << "CALL <0-4>           Request a floor\n"
              << "RUN <ms>             Advance virtual time\n"
              << "STALL <ms>           Pause control tasks while watchdog runs\n"
              << "WEIGHT <kg>          Set the load\n"
              << "OBSTRUCTION ON|OFF   Set the door obstruction sensor\n"
              << "FAULT <name>         Inject DOOR_LOCK, POSITION, MOTOR_FEEDBACK or ESTOP\n"
              << "CLEAR <name>         Restore that sensor or release ESTOP\n"
              << "RESET                Acknowledge and clear a safe fault latch\n"
              << "STATUS / HELP / QUIT\n";
}

bool readInt(std::istringstream& input, int& number) {
    std::string extra;
    if (!(input >> number)) {
        return false;
    }
    return !(input >> extra);
}

int main() {
    ElevatorController controller;
    std::cout << "========== ELEVATOR ECU ==========\n";
    showHelp();
    controller.status();

    std::string line;
    while (true) {
        std::cout << "> ";
        if (!std::getline(std::cin, line)) {
            break;
        }
        std::istringstream input(line);
        std::string command;
        input >> command;
        if (command.empty()) continue;
        if (command == "QUIT") break;

        int number = 0;
        if (command == "CALL") {
            if (readInt(input, number)) controller.call(number);
            else std::cout << "Usage: CALL <0-4>\n";
        } else if (command == "RUN" || command == "STALL") {
            if (readInt(input, number) && number >= 10 && number <= 600000 && number % 10 == 0) {
                controller.advance(number, command == "STALL");
            } else {
                std::cout << "Enter a multiple of 10 ms from 10 to 600000.\n";
            }
        } else if (command == "WEIGHT") {
            if (readInt(input, number) && number >= 0) controller.setWeight(number);
            else std::cout << "Enter a nonnegative weight in whole kilograms.\n";
        } else if (command == "FAULT" || command == "CLEAR" || command == "OBSTRUCTION") {
            std::string value;
            std::string extra;
            if (!(input >> value) || (input >> extra)) {
                std::cout << "This command needs one argument. See HELP.\n";
            } else if (command != "OBSTRUCTION") {
                controller.setFault(value, command == "FAULT");
            } else if (value == "ON" || value == "OFF") {
                controller.setObstruction(value == "ON");
            } else {
                std::cout << "Usage: OBSTRUCTION ON|OFF\n";
            }
        } else if (command == "RESET") {
            controller.reset();
        } else if (command == "STATUS") {
            controller.status();
        } else if (command == "HELP") {
            showHelp();
        } else {
            std::cout << "Unknown command. Type HELP.\n";
        }
    }
}