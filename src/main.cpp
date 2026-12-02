#include <exception>
#include <iostream>
#include <string>
namespace cider {
int run_frontend(int argc, char** argv);
std::string terminal_text(std::string s);
} // namespace cider
int main(int argc, char** argv) {
    try {
        return cider::run_frontend(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << cider::terminal_text(error.what()) << '\n';
        return 1;
    }
}
