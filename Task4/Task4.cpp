#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <thread>
#include <mutex>          
#include <shared_mutex>
#include <chrono>        
#include <random>         
#include <stdexcept>      
#include <iomanip>        

class ThreadSafeStructure {
public:
    ThreadSafeStructure() : fields{ 0, 0, 0 } {
    }

    ThreadSafeStructure(const ThreadSafeStructure&) = delete;
    ThreadSafeStructure& operator=(const ThreadSafeStructure&) = delete;

    int read(size_t index) {
        if (index >= 3) throw std::out_of_range("Index out of range");
        std::shared_lock<std::shared_mutex> lock(locks[index]);
        return fields[index];
    }

    void write(size_t index, int value) {
        if (index >= 3) throw std::out_of_range("Index out of range");

        std::unique_lock<std::shared_mutex> lock(locks[index]);
        fields[index] = value;
    }

    operator std::string() {
        std::shared_lock<std::shared_mutex> lock0(locks[0], std::defer_lock);
        std::shared_lock<std::shared_mutex> lock1(locks[1], std::defer_lock);
        std::shared_lock<std::shared_mutex> lock2(locks[2], std::defer_lock);

        std::lock(lock0, lock1, lock2);

        std::stringstream ss;
        ss << "Fields: [" << fields[0] << ", " << fields[1] << ", " << fields[2] << "]";
        return ss.str();
    }

private:
    int fields[3];
    mutable std::shared_mutex locks[3];
};

void generate_task_file(const std::string& filename, int num_ops, const std::vector<double>& weights) {
    std::ofstream out(filename);
    if (!out) {
        std::cerr << "Error creating file: " << filename << std::endl;
        return;
    }

    std::random_device rd;
    std::mt19937 gen(rd());
    std::discrete_distribution<> dist(weights.begin(), weights.end());

    for (int i = 0; i < num_ops; ++i) {
        int op_index = dist(gen);
        switch (op_index) {
        case 0: out << "read 0\n"; break;
        case 1: out << "write 0 1\n"; break;
        case 2: out << "read 1\n"; break;
        case 3: out << "write 1 1\n"; break;
        case 4: out << "read 2\n"; break;
        case 5: out << "write 2 1\n"; break;
        case 6: out << "string\n"; break;
        }
    }
}

enum class OpType { READ, WRITE, STRING };
struct Command {
    OpType type;
    int index;
    int value;
};

std::vector<Command> load_commands(const std::string& filename) {
    std::vector<Command> commands;
    std::ifstream in(filename);
    if (!in) {
        std::cerr << "Error reading file: " << filename << std::endl;
        return commands;
    }

    std::string line;
    std::string op;
    int index, value;

    while (std::getline(in, line)) {
        std::stringstream ss(line);
        ss >> op;
        if (op == "read") {
            ss >> index;
            commands.push_back({ OpType::READ, index, 0 });
        }
        else if (op == "write") {
            ss >> index >> value;
            commands.push_back({ OpType::WRITE, index, value });
        }
        else if (op == "string") {
            commands.push_back({ OpType::STRING, 0, 0 });
        }
    }
    return commands;
}

void execute_commands(ThreadSafeStructure& structure, const std::vector<Command>& commands) {
    for (const auto& cmd : commands) {
        switch (cmd.type) {
        case OpType::READ:
            (void)structure.read(cmd.index);
            break;
        case OpType::WRITE:
            structure.write(cmd.index, cmd.value);
            break;
        case OpType::STRING:
            (void)std::string(structure);
            break;
        }
    }
}

long long run_test_scenario(const std::vector<std::vector<Command>>& thread_commands) {
    ThreadSafeStructure structure;
    std::vector<std::thread> threads;

    auto start_time = std::chrono::high_resolution_clock::now();

    for (const auto& commands : thread_commands) {
        threads.emplace_back(execute_commands, std::ref(structure), std::cref(commands));
    }

    for (auto& t : threads) {
        t.join();
    }

    auto end_time = std::chrono::high_resolution_clock::now();

    return std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
}


int main() {
    const int N_OPS = 100000;

    const std::vector<double> weights_a = { 20, 5, 20, 5, 10, 20, 20 };

    const std::vector<double> weights_b = { 1, 1, 1, 1, 1, 1, 1 };

    const std::vector<double> weights_c = { 1, 1, 1, 1, 40, 40, 16 };

    std::cout << "Generating task files (" << N_OPS << " ops each)..." << std::endl;
    for (int i = 1; i <= 3; ++i) {
        generate_task_file("task_a_" + std::to_string(i) + ".txt", N_OPS, weights_a);
        generate_task_file("task_b_" + std::to_string(i) + ".txt", N_OPS, weights_b);
        generate_task_file("task_c_" + std::to_string(i) + ".txt", N_OPS, weights_c);
    }

    std::cout << "Loading commands into memory..." << std::endl;
    std::vector<std::vector<Command>> cmds_a(3), cmds_b(3), cmds_c(3);
    for (int i = 0; i < 3; ++i) {
        cmds_a[i] = load_commands("task_a_" + std::to_string(i + 1) + ".txt");
        cmds_b[i] = load_commands("task_b_" + std::to_string(i + 1) + ".txt");
        cmds_c[i] = load_commands("task_c_" + std::to_string(i + 1) + ".txt");
    }

    std::cout << "\nRunning performance tests..." << std::endl;
    std::cout << "All times in milliseconds (ms).\n" << std::endl;

    std::cout << "          | 1 Thread | 2 Threads | 3 Threads |" << std::endl;
    std::cout << "----------|----------|-----------|-----------|" << std::endl;

    long long results[3][3];

    results[0][0] = run_test_scenario({ cmds_a[0] });
    results[0][1] = run_test_scenario({ cmds_a[0], cmds_a[1] });
    results[0][2] = run_test_scenario({ cmds_a[0], cmds_a[1], cmds_a[2] });
    std::cout << "A (Match) |" << std::setw(9) << results[0][0] << " |"
        << std::setw(10) << results[0][1] << " |"
        << std::setw(10) << results[0][2] << " |" << std::endl;

    results[1][0] = run_test_scenario({ cmds_b[0] });
    results[1][1] = run_test_scenario({ cmds_b[0], cmds_b[1] });
    results[1][2] = run_test_scenario({ cmds_b[0], cmds_b[1], cmds_b[2] });
    std::cout << "B (Equal) |" << std::setw(9) << results[1][0] << " |"
        << std::setw(10) << results[1][1] << " |"
        << std::setw(10) << results[1][2] << " |" << std::endl;

    results[2][0] = run_test_scenario({ cmds_c[0] });
    results[2][1] = run_test_scenario({ cmds_c[0], cmds_c[1] });
    results[2][2] = run_test_scenario({ cmds_c[0], cmds_c[1], cmds_c[2] });
    std::cout << "C (Mismatch)|" << std::setw(9) << results[2][0] << " |"
        << std::setw(10) << results[2][1] << " |"
        << std::setw(10) << results[2][2] << " |" << std::endl;

    std::cout << "\nTest run complete." << std::endl;

    ThreadSafeStructure final_s;
    final_s.write(0, 10); final_s.write(1, 20); final_s.write(2, 30);
    std::cout << "Final structure state example: " << std::string(final_s) << std::endl;

    return 0;
}