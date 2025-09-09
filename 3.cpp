// snake.cpp
// Simple Snake game using SFML
// Build (Linux):
//   g++ -std=c++17 snake.cpp -o snake -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio
//
// On Windows use your compiler + link SFML libs (or use CMake lists provided below).
//
// Controls:
//   Arrow keys or WASD - move
//   P - pause/unpause
//   R - restart after game over
//   Esc / close window - exit
//
// Optional sound files: place "eat.wav" and "gameover.wav" next to the executable.
// If they are missing the game will run silently.

#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <deque>
#include <random>
#include <string>
#include <iostream>

using GridPos = sf::Vector2i;

struct GameConfig {
    int cols = 30;             // grid columns
    int rows = 20;             // grid rows
    int tileSize = 24;         // pixel tile size
    int initialLength = 4;
    int baseSpeed = 6;         // base moves per second
    int scorePerFood = 1;
    int scoreToLevelUp = 5;    // every N points -> level up
};

enum class Dir { Up, Down, Left, Right };

class SnakeGame {
public:
    SnakeGame(const GameConfig& cfg)
    : cfg(cfg),
      mt(rd()),
      rngCols(0, cfg.cols - 1),
      rngRows(0, cfg.rows - 1),
      window(sf::VideoMode(cfg.cols * cfg.tileSize, cfg.rows * cfg.tileSize + 48), "SFML Snake"),
      fontLoaded(false)
    {
        window.setFramerateLimit(60);
        cellRect.setSize({(float)cfg.tileSize - 1.0f, (float)cfg.tileSize - 1.0f});
        cellRect.setOutlineThickness(0.0f);

        // load a default font shipped with system if available, otherwise fallback
        if (font.loadFromFile("Arial.ttf")) { fontLoaded = true; }
        else if (font.loadFromFile("DejaVuSans.ttf")) { fontLoaded = true; } // common on linux
        else {
            // try SFML's built-in if available — but we'll still work without text fonts (rare)
            fontLoaded = false;
        }

        uiText.setFont(fontLoaded ? font : sf::Font());
        uiText.setCharacterSize(18);
        uiText.setFillColor(sf::Color::White);
        uiText.setPosition(6.0f, (float)cfg.rows * cfg.tileSize + 6.0f);

        // optional sounds
        if (eatBuffer.loadFromFile("eat.wav")) {
            eatSound.setBuffer(eatBuffer);
            hasEatSound = true;
        }
        if (gameOverBuffer.loadFromFile("gameover.wav")) {
            gameOverSound.setBuffer(gameOverBuffer);
            hasGameOverSound = true;
        }

        startNewGame();
    }

    void run() {
        sf::Clock clock;
        double accumulator = 0.0;
        while (window.isOpen()) {
            processEvents();
            if (!paused && !gameOver) {
                double dt = clock.restart().asSeconds();
                accumulator += dt;
                // tick frequency determined by current delay
                double delay = currentDelay();
                while (accumulator >= delay) {
                    update();
                    accumulator -= delay;
                }
            } else {
                // when paused or game over, just reset clock to avoid big dt
                clock.restart();
            }
            render();
        }
    }

private:
    // --- state
    GameConfig cfg;
    std::deque<GridPos> snake;
    Dir dir = Dir::Right;
    Dir nextDir = Dir::Right;
    GridPos food;
    bool paused = false;
    bool gameOver = false;
    int score = 0;
    int level = 1;

    // rendering
    sf::RenderWindow window;
    sf::RectangleShape cellRect;
    sf::Font font;
    bool fontLoaded;
    sf::Text uiText;

    // random
    std::random_device rd;
    std::mt19937 mt;
    std::uniform_int_distribution<int> rngCols;
    std::uniform_int_distribution<int> rngRows;

    // audio
    sf::SoundBuffer eatBuffer, gameOverBuffer;
    sf::Sound eatSound, gameOverSound;
    bool hasEatSound = false;
    bool hasGameOverSound = false;

    // helpers
    double currentDelay() const {
        // Moves per second = baseSpeed + (level-1)
        // level = 1 + score/scoreToLevelUp
        int movesPerSec = cfg.baseSpeed + (level - 1);
        double delay = 1.0 / static_cast<double>(movesPerSec);
        return delay;
    }

    void startNewGame() {
        snake.clear();
        int midx = cfg.cols / 2;
        int midy = cfg.rows / 2;
        for (int i = 0; i < cfg.initialLength; ++i) {
            snake.push_back({midx - i, midy});
        }
        dir = Dir::Right;
        nextDir = Dir::Right;
        score = 0;
        level = 1;
        paused = false;
        gameOver = false;
        placeFood();
    }

    void placeFood() {
        // place food at random position not colliding with snake
        for (int tries = 0; tries < 10000; ++tries) {
            GridPos p{rngCols(mt), rngRows(mt)};
            bool ok = true;
            for (auto &s : snake) {
                if (s == p) { ok = false; break; }
            }
            if (ok) { food = p; return; }
        }
        // fallback (shouldn't happen)
        food = {0, 0};
    }

    void processEvents() {
        sf::Event ev;
        while (window.pollEvent(ev)) {
            if (ev.type == sf::Event::Closed) window.close();

            if (ev.type == sf::Event::KeyPressed) {
                if (ev.key.code == sf::Keyboard::P) paused = !paused;
                else if (ev.key.code == sf::Keyboard::R && gameOver) startNewGame();
                else if (ev.key.code == sf::Keyboard::Escape) window.close();

                // movement keys: set nextDir (but prevent direct reverse)
                if (ev.key.code == sf::Keyboard::Up || ev.key.code == sf::Keyboard::W) {
                    if (dir != Dir::Down) nextDir = Dir::Up;
                } else if (ev.key.code == sf::Keyboard::Down || ev.key.code == sf::Keyboard::S) {
                    if (dir != Dir::Up) nextDir = Dir::Down;
                } else if (ev.key.code == sf::Keyboard::Left || ev.key.code == sf::Keyboard::A) {
                    if (dir != Dir::Right) nextDir = Dir::Left;
                } else if (ev.key.code == sf::Keyboard::Right || ev.key.code == sf::Keyboard::D) {
                    if (dir != Dir::Left) nextDir = Dir::Right;
                }
            }
        }
    }

    void update() {
        if (gameOver || paused) return;
        dir = nextDir;
        GridPos head = snake.front();
        GridPos newHead = head;
        switch (dir) {
            case Dir::Up:    newHead.y -= 1; break;
            case Dir::Down:  newHead.y += 1; break;
            case Dir::Left:  newHead.x -= 1; break;
            case Dir::Right: newHead.x += 1; break;
        }

        // wrap-around movement OR treat edges as death?
        // We'll treat edges as death for more challenge:
        if (newHead.x < 0 || newHead.x >= cfg.cols || newHead.y < 0 || newHead.y >= cfg.rows) {
            triggerGameOver();
            return;
        }

        // self-collision
        for (const auto &s : snake) {
            if (s == newHead) { triggerGameOver(); return; }
        }

        // move
        snake.push_front(newHead);

        // ate food?
        if (newHead == food) {
            score += cfg.scorePerFood;
            // increase level every scoreToLevelUp points
            level = 1 + (score / cfg.scoreToLevelUp);
            placeFood();
            if (hasEatSound) eatSound.play();
        } else {
            // pop tail
            snake.pop_back();
        }
    }

    void triggerGameOver() {
        gameOver = true;
        if (hasGameOverSound) gameOverSound.play();
    }

    void render() {
        window.clear(sf::Color(20, 20, 30)); // dark background

        // draw grid background (subtle)
        for (int y = 0; y < cfg.rows; ++y) {
            for (int x = 0; x < cfg.cols; ++x) {
                cellRect.setPosition((float)(x * cfg.tileSize), (float)(y * cfg.tileSize));
                cellRect.setFillColor(sf::Color(30, 30, 40));
                window.draw(cellRect);
            }
        }

        // draw food
        cellRect.setPosition((float)(food.x * cfg.tileSize), (float)(food.y * cfg.tileSize));
        cellRect.setFillColor(sf::Color::Red);
        window.draw(cellRect);

        // draw snake: head brighter
        bool first = true;
        for (const auto &s : snake) {
            cellRect.setPosition((float)(s.x * cfg.tileSize), (float)(s.y * cfg.tileSize));
            if (first) {
                cellRect.setFillColor(sf::Color(120, 220, 120)); // head
                first = false;
            } else {
                cellRect.setFillColor(sf::Color(60, 180, 90)); // body
            }
            window.draw(cellRect);
        }

        // draw UI bar (bottom)
        sf::RectangleShape uiBar;
        uiBar.setSize({(float)(cfg.cols * cfg.tileSize), 48.0f});
        uiBar.setPosition(0.0f, (float)cfg.rows * cfg.tileSize);
        uiBar.setFillColor(sf::Color(10, 10, 18));
        window.draw(uiBar);

        // draw text
        std::string status = "Score: " + std::to_string(score) + "   Level: " + std::to_string(level) +
                             "   Speed: " + std::to_string(cfg.baseSpeed + (level - 1)) +
                             "   (P: pause, R: restart)";
        if (!fontLoaded) {
            // when no font loaded, we skip drawing text (rare)
        } else {
            uiText.setString(status);
            window.draw(uiText);

            if (paused) {
                sf::Text t("PAUSED", font, 40);
                t.setStyle(sf::Text::Bold);
                t.setFillColor(sf::Color::Yellow);
                centerText(t, cfg.cols * cfg.tileSize, cfg.rows * cfg.tileSize / 2);
                window.draw(t);
            }
            if (gameOver) {
                sf::Text t("GAME OVER", font, 48);
                t.setStyle(sf::Text::Bold);
                t.setFillColor(sf::Color::Red);
                centerText(t, cfg.cols * cfg.tileSize, cfg.rows * cfg.tileSize / 2 - 20);
                sf::Text t2("Press R to restart", font, 20);
                centerText(t2, cfg.cols * cfg.tileSize, cfg.rows * cfg.tileSize / 2 + 30);
                window.draw(t);
                window.draw(t2);
            }
        }

        window.display();
    }

    void centerText(sf::Text &t, int areaW, int centerY) {
        sf::FloatRect bb = t.getLocalBounds();
        t.setOrigin(bb.left + bb.width / 2.0f, bb.top + bb.height / 2.0f);
        t.setPosition((float)areaW / 2.0f, (float)centerY);
    }
};

int main() {
    GameConfig cfg;
    // you can tweak cfg here or make CLI args to change resolution
    SnakeGame game(cfg);
    game.run();
    return 0;
}
