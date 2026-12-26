#include <conio.h>
#include <windows.h>

#include <chrono>
#include <deque>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>

// ============================================================================
// Value Types
// ============================================================================
struct Vec2 {
    int x = 0;
    int y = 0;
    bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }
};

enum class Direction { Up, Down, Left, Right };

// ============================================================================
// RAII Console Guard (hides cursor during play, restores cleanly on exit)
// ============================================================================
class ConsoleGuard {
public:
    ConsoleGuard() : out_(GetStdHandle(STD_OUTPUT_HANDLE)) {
        GetConsoleCursorInfo(out_, &orig_cursor_);
        CONSOLE_CURSOR_INFO hidden = orig_cursor_;
        hidden.bVisible = FALSE;
        SetConsoleCursorInfo(out_, &hidden);
        system("cls");
    }

    ~ConsoleGuard() {
        SetConsoleCursorInfo(out_, &orig_cursor_);
        std::cout << "\x1b[0m\n";
    }

    ConsoleGuard(const ConsoleGuard&) = delete;
    ConsoleGuard& operator=(const ConsoleGuard&) = delete;

    void move_home() const {
        COORD pos{0, 0};
        SetConsoleCursorPosition(out_, pos);
    }

private:
    HANDLE out_;
    CONSOLE_CURSOR_INFO orig_cursor_{};
};

// ============================================================================
// OOP Game Entities
// ============================================================================
class Snake {
public:
    Snake(Vec2 start, int initial_len) : dir_(Direction::Right), pending_dir_(Direction::Right) {
        for (int i = 0; i < initial_len; ++i) {
            body_.push_back({start.x - i, start.y});
        }
    }

    void set_direction(Direction d) {
        // Prevent instant 180-degree reversal into self
        bool opposite =
            (dir_ == Direction::Up && d == Direction::Down) ||
            (dir_ == Direction::Down && d == Direction::Up) ||
            (dir_ == Direction::Left && d == Direction::Right) ||
            (dir_ == Direction::Right && d == Direction::Left);
        if (!opposite) pending_dir_ = d;
    }

    Vec2 next_head() const {
        Vec2 h = body_.front();
        switch (pending_dir_) {
        case Direction::Up:    --h.y; break;
        case Direction::Down:  ++h.y; break;
        case Direction::Left:  --h.x; break;
        case Direction::Right: ++h.x; break;
        }
        return h;
    }

    void step(bool grow) {
        dir_ = pending_dir_;
        body_.push_front(next_head());
        if (!grow) body_.pop_back();
    }

    bool occupies(const Vec2& p, bool skip_head = false) const {
        for (std::size_t i = skip_head ? 1 : 0; i < body_.size(); ++i) {
            if (body_[i] == p) return true;
        }
        return false;
    }

    const std::deque<Vec2>& body() const { return body_; }
    Vec2 head() const { return body_.front(); }

private:
    std::deque<Vec2> body_;
    Direction dir_;
    Direction pending_dir_;
};

class GameEngine {
public:
    static constexpr int kWidth = 34;
    static constexpr int kHeight = 16;

    GameEngine()
        : snake_({kWidth / 2, kHeight / 2}, 4),
          rng_(std::random_device{}()),
          high_score_(load_high_score()) {
        spawn_food();
    }

    void reset() {
        snake_ = Snake({kWidth / 2, kHeight / 2}, 4);
        score_ = 0;
        game_over_ = false;
        tick_sec_ = 0.13;
        spawn_food();
    }

    void handle_key(int key) {
        if (key == 'q' || key == 'Q' || key == 27) { // Q or ESC
            quit_ = true;
            return;
        }
        if (game_over_ && (key == 'r' || key == 'R')) {
            reset();
            return;
        }
        if (key == 'w' || key == 'W' || key == 72) snake_.set_direction(Direction::Up);
        if (key == 's' || key == 'S' || key == 80) snake_.set_direction(Direction::Down);
        if (key == 'a' || key == 'A' || key == 75) snake_.set_direction(Direction::Left);
        if (key == 'd' || key == 'D' || key == 77) snake_.set_direction(Direction::Right);
    }

    void tick() {
        if (game_over_) return;
        Vec2 next = snake_.next_head();

        // Wall collision
        if (next.x < 0 || next.x >= kWidth || next.y < 0 || next.y >= kHeight) {
            trigger_game_over();
            return;
        }
        // Self collision
        if (snake_.occupies(next)) {
            trigger_game_over();
            return;
        }

        bool ate = (next == food_);
        snake_.step(ate);
        if (ate) {
            score_ += 10;
            if (score_ > high_score_) {
                high_score_ = score_;
                save_high_score(high_score_);
            }
            // Gently speed up as score rises
            if (tick_sec_ > 0.055) tick_sec_ -= 0.004;
            spawn_food();
        }
    }

    std::string render_frame() const {
        std::string grid(static_cast<std::size_t>(kWidth * kHeight), ' ');
        grid[static_cast<std::size_t>(food_.y * kWidth + food_.x)] = '*';
        const auto& body = snake_.body();
        for (std::size_t i = 0; i < body.size(); ++i) {
            grid[static_cast<std::size_t>(body[i].y * kWidth + body[i].x)] = (i == 0) ? '@' : 'o';
        }

        std::ostringstream oss;
        oss << "=== C++ SNAKE ===  Score: " << score_ << "  Best: " << high_score_ << "   \n";
        oss << "+" << std::string(kWidth, '-') << "+\n";
        for (int y = 0; y < kHeight; ++y) {
            oss << "|";
            oss.write(&grid[static_cast<std::size_t>(y * kWidth)], kWidth);
            oss << "|\n";
        }
        oss << "+" << std::string(kWidth, '-') << "+\n";
        if (game_over_) {
            oss << "GAME OVER! Press [R] to restart or [Q] to quit.       \n";
        } else {
            oss << "Controls: WASD / Arrow Keys | [Q] Quit                \n";
        }
        return oss.str();
    }

    bool should_quit() const { return quit_; }
    bool is_game_over() const { return game_over_; }
    double tick_interval_sec() const { return tick_sec_; }
    int score() const { return score_; }
    Vec2 snake_head() const { return snake_.head(); }

private:
    static constexpr const char* kHighScoreFile = "snake_highscore.txt";

    Snake snake_;
    Vec2 food_{};
    std::mt19937 rng_;
    int score_ = 0;
    int high_score_ = 0;
    bool game_over_ = false;
    bool quit_ = false;
    double tick_sec_ = 0.13;

    void trigger_game_over() { game_over_ = true; }

    void spawn_food() {
        std::uniform_int_distribution<int> dx(0, kWidth - 1);
        std::uniform_int_distribution<int> dy(0, kHeight - 1);
        for (int attempt = 0; attempt < 500; ++attempt) {
            Vec2 cand{dx(rng_), dy(rng_)};
            if (!snake_.occupies(cand)) {
                food_ = cand;
                return;
            }
        }
    }

    static int load_high_score() {
        std::ifstream f(kHighScoreFile);
        int best = 0;
        if (f >> best) return best;
        return 0;
    }

    static void save_high_score(int best) {
        std::ofstream f(kHighScoreFile);
        if (f) f << best;
    }
};

int main(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "--self-test") {
        GameEngine test_engine;
        Vec2 start = test_engine.snake_head();
        test_engine.tick();
        Vec2 after = test_engine.snake_head();
        if (after.x == start.x + 1 && after.y == start.y && !test_engine.is_game_over()) {
            std::cout << "Snake self-test OK: moved (" << start.x << "," << start.y
                      << ") -> (" << after.x << "," << after.y << ")\n";
            return 0;
        }
        std::cerr << "Snake self-test FAILED!\n";
        return 1;
    }

    ConsoleGuard console;
    GameEngine engine;

    // Fixed-timestep accumulator loop (standard game engine architecture!)
    using clock = std::chrono::steady_clock;
    auto prev = clock::now();
    double accumulator = 0.0;

    while (!engine.should_quit()) {
        // 1. Non-blocking Input
        while (_kbhit()) {
            int ch = _getch();
            if (ch == 0 || ch == 224) {
                ch = _getch(); // Extended arrow key code
            }
            engine.handle_key(ch);
        }

        // 2. Fixed-Timestep Simulation Update
        auto now = clock::now();
        double dt = std::chrono::duration<double>(now - prev).count();
        prev = now;
        accumulator += dt;
        while (accumulator >= engine.tick_interval_sec()) {
            engine.tick();
            accumulator -= engine.tick_interval_sec();
        }

        // 3. Render (overwrite from cursor home = zero screen flicker!)
        console.move_home();
        std::cout << engine.render_frame() << std::flush;

        std::this_thread::sleep_for(std::chrono::milliseconds(16)); // ~60 Hz input/render poll
    }

    return 0;
}
