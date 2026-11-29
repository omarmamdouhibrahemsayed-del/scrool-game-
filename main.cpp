#include <raylib.h>
#include <vector>
#include <string>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <algorithm>

// --- إعدادات النافذة واللعبة ---
constexpr int SCREEN_WIDTH = 500;
constexpr int SCREEN_HEIGHT = 700;
constexpr int TARGET_FPS = 60;
constexpr float WALL_WIDTH = 25.0f;

constexpr Color WALL_COLOR = { 45, 30, 60, 255 };
constexpr Color WIN_BG_COLOR = { 15, 45, 30, 255 };
constexpr Color LOSE_BG_COLOR = { 45, 15, 15, 255 };

constexpr Color SKIN_COLOR = { 235, 190, 150, 255 };
constexpr Color JACKET_BLUE = { 50, 125, 175, 255 };
constexpr Color TSHIRT_BLACK = { 25, 25, 25, 255 };
constexpr Color PANTS_DARK = { 40, 50, 65, 255 };
constexpr Color CAP_COLOR = { 60, 55, 45, 255 };

enum class GameState {
    MENU = 1,
    PLAYING = 2,
    STAGE_CLEAR = 3,
    GAME_OVER = 4
};

enum class WaveType {
    SQUARE,
    TRIANGLE,
    SINE,
    NOISE
};

struct StageTheme {
    Color bg;
    Color platform;
    Color edge;
    Color full;
    const char* name;
};

const StageTheme STAGE_THEMES[] = {
    { { 12, 18, 45, 255 }, { 210, 110, 40, 255 }, { 250, 180, 70, 255 }, { 40, 180, 220, 255 }, "Tower Base" },
    { { 45, 10, 30, 255 }, { 180, 40, 90, 255 }, { 240, 100, 150, 255 }, { 50, 210, 120, 255 }, "Magma Core" },
    { { 10, 40, 35, 255 }, { 30, 160, 140, 255 }, { 100, 230, 210, 255 }, { 220, 180, 40, 255 }, "Emerald Sky" },
    { { 20, 25, 60, 255 }, { 140, 70, 200, 255 }, { 200, 130, 255, 255 }, { 255, 100, 180, 255 }, "Neon Heights" }
};
constexpr int STAGE_COUNT = sizeof(STAGE_THEMES) / sizeof(STAGE_THEMES[0]);

float RandFloat(float minVal, float maxVal) {
    return minVal + static_cast<float>(rand()) / (static_cast<float>(RAND_MAX) / (maxVal - minVal));
}

int RandInt(int minVal, int maxVal) {
    return minVal + (rand() % (maxVal - minVal + 1));
}

// --- محرك صوت برمجي مدمج (بدون ملفات خارجية) ---
struct ToneEffect {
    WaveType type = WaveType::SINE;
    float freq = 440.0f;
    float duration = 0.1f;
    float elapsed = 0.0f;
    float phase = 0.0f;
    bool active = false;
    float volume = 0.22f;

    void Trigger(WaveType wType, float f, float dur, float vol = 0.22f) {
        type = wType;
        freq = f;
        duration = dur;
        elapsed = 0.0f;
        phase = 0.0f;
        volume = vol;
        active = true;
    }

    float NextSample(float sampleRate) {
        if (!active) return 0.0f;
        elapsed += 1.0f / sampleRate;
        if (elapsed >= duration) {
            active = false;
            return 0.0f;
        }

        float env = 1.0f - (elapsed / duration);
        float sample = 0.0f;
        phase += freq / sampleRate;
        if (phase >= 1.0f) phase -= 1.0f;

        if (type == WaveType::SQUARE) {
            sample = (phase < 0.5f) ? 1.0f : -1.0f;
        } else if (type == WaveType::TRIANGLE) {
            sample = 4.0f * std::fabs(phase - 0.5f) - 1.0f;
        } else if (type == WaveType::SINE) {
            sample = std::sin(2.0f * PI * phase);
        } else if (type == WaveType::NOISE) {
            sample = RandFloat(-1.0f, 1.0f);
        }

        return sample * env * volume;
    }
};

class ProceduralAudio {
public:
    bool ready = false;
    AudioStream stream{};
    static constexpr int SAMPLE_RATE = 22050;

    // مؤثرات متزامنة
    ToneEffect sfxJump;
    ToneEffect sfxSuperJump;
    ToneEffect sfxBounce;
    ToneEffect sfxWin;
    ToneEffect sfxFail;

    bool musicPlaying = false;
    float musicPhase = 0.0f;
    float beatTimer = 0.0f;
    int stepIndex = 0;
    float currentNoteFreq = 220.0f;

    // نغمات خلفية بإيقاع 140 BPM
    const float melody[16] = {
        220.0f, 0.0f, 261.63f, 293.66f,
        329.63f, 0.0f, 293.66f, 261.63f,
        246.94f, 0.0f, 293.66f, 329.63f,
        392.00f, 329.63f, 293.66f, 261.63f
    };

    void Init() {
        InitAudioDevice();
        if (IsAudioDeviceReady()) {
            SetAudioStreamBufferSizeDefault(1024);
            stream = LoadAudioStream(SAMPLE_RATE, 16, 1);
            PlayAudioStream(stream);
            ready = true;
        }
    }

    void StartMusic() {
        musicPlaying = true;
        beatTimer = 0.0f;
        stepIndex = 0;
        currentNoteFreq = melody[0];
    }

    void StopMusic() {
        musicPlaying = false;
    }

    void Update() {
        if (!ready) return;

        if (IsAudioStreamProcessed(stream)) {
            constexpr int BUFFER_SAMPLES = 1024;
            short buffer[BUFFER_SAMPLES];

            // مدة الخطوة (16th note عند 140 BPM)
            float stepDuration = 60.0f / 140.0f / 4.0f;

            for (int i = 0; i < BUFFER_SAMPLES; i++) {
                float mix = 0.0f;

                if (musicPlaying) {
                    beatTimer += 1.0f / SAMPLE_RATE;
                    if (beatTimer >= stepDuration) {
                        beatTimer -= stepDuration;
                        stepIndex = (stepIndex + 1) % 16;
                        currentNoteFreq = melody[stepIndex];
                    }

                    if (currentNoteFreq > 0.0f) {
                        musicPhase += currentNoteFreq / SAMPLE_RATE;
                        if (musicPhase >= 1.0f) musicPhase -= 1.0f;
                        float wave = (musicPhase < 0.5f) ? 1.0f : -1.0f;
                        mix += wave * 0.055f;
                    }
                }

                mix += sfxJump.NextSample(SAMPLE_RATE);
                mix += sfxSuperJump.NextSample(SAMPLE_RATE);
                mix += sfxBounce.NextSample(SAMPLE_RATE);
                mix += sfxWin.NextSample(SAMPLE_RATE);
                mix += sfxFail.NextSample(SAMPLE_RATE);

                mix = std::max(-0.95f, std::min(0.95f, mix));
                buffer[i] = static_cast<short>(mix * 32767.0f);
            }

            UpdateAudioStream(stream, buffer, BUFFER_SAMPLES);
        }
    }

    void Shutdown() {
        if (ready) {
            StopAudioStream(stream);
            UnloadAudioStream(stream);
            CloseAudioDevice();
            ready = false;
        }
    }
};

struct Particle {
    float x, y;
    float vx, vy;
    Color color;
    int lifetime;
    float size;

    Particle(float px, float py, Color col)
        : x(px), y(py),
          vx(RandFloat(-3.0f, 3.0f)),
          vy(RandFloat(-4.0f, -1.0f)),
          color(col),
          lifetime(RandInt(15, 30)),
          size(RandFloat(3.0f, 6.0f)) {}

    void Update() {
        x += vx;
        y += vy;
        vy += 0.2f;
        lifetime--;
    }

    void Draw(float cameraY) const {
        if (lifetime > 0) {
            DrawCircle(static_cast<int>(x), static_cast<int>(y - cameraY), size, color);
        }
    }
};

class IcyTowerGame;

class Player {
public:
    float width = 36.0f;
    float height = 52.0f;
    float x = SCREEN_WIDTH / 2.0f - 18.0f;
    float y = SCREEN_HEIGHT - 92.0f;
    float prevY = SCREEN_HEIGHT - 92.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    bool onGround = false;
    bool facingRight = true;
    float rotation = 0.0f;
    bool isFlipping = false;
    bool wallBounced = false;

    void Update(bool left, bool right, ProceduralAudio& audio, IcyTowerGame& game);
    void Jump(ProceduralAudio& audio, IcyTowerGame& game);
    void Draw(float cameraY) const;
};

class Platform {
public:
    int y;
    int height = 18;
    int levelNum;
    bool isFullWidth;
    int x;
    int width;

    Platform(int py, int lvl, bool fullWidth)
        : y(py), levelNum(lvl), isFullWidth(fullWidth) {
        if (isFullWidth) {
            x = 25;
            width = SCREEN_WIDTH - 50;
        } else {
            int minW = 110;
            int maxW = std::max(minW, 230 - (levelNum / 10) * 10);
            width = RandInt(minW, maxW);
            x = RandInt(30, SCREEN_WIDTH - width - 30);
        }
    }

    void Draw(float cameraY, const StageTheme& theme) const {
        int drawY = static_cast<int>(static_cast<float>(y) - cameraY);
        Color color = isFullWidth ? theme.full : theme.platform;

        Rectangle bodyRect = { static_cast<float>(x), static_cast<float>(drawY),
                               static_cast<float>(width), static_cast<float>(height) };
        DrawRectangleRounded(bodyRect, 0.45f, 8, color);

        Rectangle edgeRect = { static_cast<float>(x), static_cast<float>(drawY),
                               static_cast<float>(width), 5.0f };
        DrawRectangleRounded(edgeRect, 0.4f, 6, theme.edge);

        std::string lvlStr = std::to_string(levelNum);
        DrawText(lvlStr.c_str(), x + 8, drawY + 2, 12, WHITE);
    }
};

class IcyTowerGame {
public:
    GameState currentState = GameState::MENU;
    int currentStageIdx = 0;
    int highestLevel = 0;
    int highScore = 0;
    int stageLevel = 0;
    int lastPlatformLevel = 0;

    std::string comboText = "";
    int comboTimer = 0;
    float comboBarVal = 0.0f;

    float cameraY = 0.0f;
    float baseScrollSpeed = 0.4f;
    float speedFactor = 0.012f;
    int shakeAmount = 0;

    Player player;
    std::vector<Platform> platforms;
    std::vector<Particle> particles;
    ProceduralAudio audio;

    Rectangle startBtn = { 150.0f, 320.0f, 200.0f, 50.0f };
    Rectangle btnLeft = { 20.0f, SCREEN_HEIGHT - 90.0f, 80.0f, 70.0f };
    Rectangle btnRight = { 110.0f, SCREEN_HEIGHT - 90.0f, 80.0f, 70.0f };
    Rectangle btnJump = { SCREEN_WIDTH - 110.0f, SCREEN_HEIGHT - 90.0f, 90.0f, 70.0f };

    bool keyLeft = false;
    bool keyRight = false;
    bool pointerActive = false;
    Vector2 pointerPos = { 0.0f, 0.0f };

    IcyTowerGame() {
        srand(static_cast<unsigned int>(time(nullptr)));
        audio.Init();
    }

    ~IcyTowerGame() {
        audio.Shutdown();
    }

    bool LeftPressed() const {
        bool touchL = pointerActive && CheckCollisionPointRec(pointerPos, btnLeft);
        return keyLeft || touchL;
    }

    bool RightPressed() const {
        bool touchR = pointerActive && CheckCollisionPointRec(pointerPos, btnRight);
        return keyRight || touchR;
    }

    void TriggerShake(int amount) {
        shakeAmount = amount;
    }

    void AddParticles(float px, float py, Color col) {
        for (int i = 0; i < 6; i++) {
            particles.emplace_back(px, py, col);
        }
    }

    void InitGame(bool nextStage = false) {
        if (!nextStage) {
            currentStageIdx = RandInt(0, STAGE_COUNT - 1);
            highestLevel = 0;
        }

        stageLevel = 0;
        lastPlatformLevel = 0;
        player = Player();
        platforms.clear();
        particles.clear();
        pointerActive = false;

        baseScrollSpeed = 0.4f;
        speedFactor = 0.012f;

        Platform basePlatform(SCREEN_HEIGHT - 40, 0, true);
        basePlatform.x = SCREEN_WIDTH / 2 - 120;
        basePlatform.width = 240;
        platforms.push_back(basePlatform);

        for (int i = 1; i < 15; i++) {
            bool isFull = (i % 20 == 0);
            platforms.emplace_back(SCREEN_HEIGHT - 40 - i * 70, i, isFull);
        }

        cameraY = 0.0f;
        comboText = "";
        comboTimer = 0;
        comboBarVal = 0.0f;
    }

    void StartGame(bool nextStage = false) {
        InitGame(nextStage);
        audio.StopMusic();
        audio.StartMusic();
        currentState = GameState::PLAYING;
    }

    void UpdateGame() {
        player.Update(LeftPressed(), RightPressed(), audio, *this);

        float targetCameraY = player.y - SCREEN_HEIGHT / 2.0f;
        if (targetCameraY < cameraY) {
            cameraY += (targetCameraY - cameraY) * 0.1f;
        }

        if (stageLevel >= 1) {
            cameraY -= (baseScrollSpeed + (highestLevel * speedFactor));
        }

        player.onGround = false;

        if (comboBarVal > 0.0f) {
            comboBarVal -= 0.8f;
            if (comboBarVal <= 0.0f) comboBarVal = 0.0f;
        }

        if (comboTimer > 0) {
            comboTimer--;
        }

        for (auto it = particles.begin(); it != particles.end(); ) {
            it->Update();
            if (it->lifetime <= 0) {
                it = particles.erase(it);
            } else {
                ++it;
            }
        }

        if (shakeAmount > 0) {
            shakeAmount--;
        }

        float prevBottom = player.prevY + player.height;
        float currBottom = player.y + player.height;

        if (player.vy >= 0.0f) {
            for (const auto& p : platforms) {
                float pTop = static_cast<float>(p.y);
                if (prevBottom <= pTop + 8.0f && currBottom >= pTop) {
                    if ((player.x + player.width >= p.x + 5.0f) && (player.x <= p.x + p.width - 5.0f)) {
                        player.y = pTop - player.height;
                        player.vy = 0.0f;
                        player.onGround = true;

                        int levelDiff = p.levelNum - lastPlatformLevel;
                        if (levelDiff >= 2) {
                            if (levelDiff == 2) comboText = "GOOD!";
                            else if (levelDiff == 3) comboText = "SWEET!";
                            else if (levelDiff == 4) comboText = "GREAT!";
                            else comboText = "SUPER " + std::string(levelDiff - 4, '!');

                            comboTimer = 60;
                            comboBarVal = std::min(100.0f, comboBarVal + (levelDiff * 22.0f));
                        }

                        lastPlatformLevel = p.levelNum;
                        if (p.levelNum > stageLevel) {
                            int diff = p.levelNum - stageLevel;
                            stageLevel = p.levelNum;
                            highestLevel += diff;
                            if (stageLevel > highScore) {
                                highScore = stageLevel;
                            }
                        }

                        if (stageLevel >= 100) {
                            audio.StopMusic();
                            currentState = GameState::STAGE_CLEAR;
                            audio.sfxWin.Trigger(WaveType::SINE, 520.0f, 0.5f, 0.25f);
                        }
                        break;
                    }
                }
            }
        }

        float highestPlatformY = static_cast<float>(SCREEN_HEIGHT);
        int maxLvl = 0;
        for (const auto& p : platforms) {
            if (static_cast<float>(p.y) < highestPlatformY) {
                highestPlatformY = static_cast<float>(p.y);
            }
            if (p.levelNum > maxLvl) {
                maxLvl = p.levelNum;
            }
        }

        if (highestPlatformY > cameraY - 100.0f) {
            int nextLvl = maxLvl + 1;
            bool isFull = (nextLvl % 20 == 0);
            platforms.emplace_back(static_cast<int>(highestPlatformY) - 70, nextLvl, isFull);
        }

        platforms.erase(
            std::remove_if(platforms.begin(), platforms.end(),
                           [this](const Platform& p) {
                               return (static_cast<float>(p.y) - cameraY) > (SCREEN_HEIGHT + 50.0f);
                           }),
            platforms.end());

        if (player.y - cameraY > SCREEN_HEIGHT) {
            audio.StopMusic();
            currentState = GameState::GAME_OVER;
            audio.sfxFail.Trigger(WaveType::NOISE, 150.0f, 0.4f, 0.25f);
        }
    }

    void DrawTouchControls() const {
        Color leftCol = LeftPressed() ? Color{ 255, 255, 255, 120 } : Color{ 255, 255, 255, 60 };
        Color rightCol = RightPressed() ? Color{ 255, 255, 255, 120 } : Color{ 255, 255, 255, 60 };
        Color jumpCol = { 0, 255, 150, 90 };

        DrawRectangleRounded(btnLeft, 0.2f, 8, leftCol);
        DrawRectangleRounded(btnRight, 0.2f, 8, rightCol);
        DrawRectangleRounded(btnJump, 0.2f, 8, jumpCol);

        DrawText("<-", static_cast<int>(btnLeft.x + 28), static_cast<int>(btnLeft.y + 25), 18, WHITE);
        DrawText("->", static_cast<int>(btnRight.x + 28), static_cast<int>(btnRight.y + 25), 18, WHITE);
        DrawText("JUMP", static_cast<int>(btnJump.x + 20), static_cast<int>(btnJump.y + 25), 18, WHITE);
    }

    void DrawMenu() const {
        const char* title = "ICY TOWER - EGYPT";
        int titleW = MeasureText(title, 28);
        DrawText(title, SCREEN_WIDTH / 2 - titleW / 2, 170, 28, WHITE);

        if (highScore > 0) {
            std::string bestStr = "Best Score: Floor " + std::to_string(highScore);
            int bestW = MeasureText(bestStr.c_str(), 18);
            DrawText(bestStr.c_str(), SCREEN_WIDTH / 2 - bestW / 2, 230, 18, GOLD);
        }

        DrawRectangleRounded(startBtn, 0.35f, 10, Color{ 40, 180, 80, 255 });
        const char* startTxt = "START GAME";
        int startW = MeasureText(startTxt, 18);
        DrawText(startTxt, static_cast<int>(startBtn.x + startBtn.width / 2.0f - startW / 2.0f),
                 static_cast<int>(startBtn.y + 16), 18, WHITE);
    }

    void Draw() {
        int shakeX = (shakeAmount > 0) ? RandInt(-shakeAmount, shakeAmount) : 0;
        int shakeY = (shakeAmount > 0) ? RandInt(-shakeAmount, shakeAmount) : 0;

        const StageTheme& theme = STAGE_THEMES[currentStageIdx % STAGE_COUNT];

        BeginDrawing();

        if (currentState == GameState::STAGE_CLEAR) {
            ClearBackground(WIN_BG_COLOR);
        } else if (currentState == GameState::GAME_OVER) {
            ClearBackground(LOSE_BG_COLOR);
        } else {
            ClearBackground(theme.bg);
        }

        DrawRectangle(shakeX, shakeY, static_cast<int>(WALL_WIDTH), SCREEN_HEIGHT, WALL_COLOR);
        DrawRectangle(SCREEN_WIDTH - static_cast<int>(WALL_WIDTH) + shakeX, shakeY,
                      static_cast<int>(WALL_WIDTH), SCREEN_HEIGHT, WALL_COLOR);

        if (currentState == GameState::MENU) {
            DrawMenu();
            EndDrawing();
            return;
        }

        for (const auto& p : platforms) {
            p.Draw(cameraY - static_cast<float>(shakeY), theme);
        }

        for (const auto& particle : particles) {
            particle.Draw(cameraY - static_cast<float>(shakeY));
        }

        if (currentState == GameState::PLAYING) {
            player.Draw(cameraY - static_cast<float>(shakeY));
            DrawTouchControls();
        }

        std::string floorStr = "Floor: " + std::to_string(stageLevel) + " / 100";
        DrawText(floorStr.c_str(), 35, 20, 26, YELLOW);

        if (comboTimer > 0 && !comboText.empty()) {
            DrawText(comboText.c_str(), SCREEN_WIDTH - 160, 20, 26, Color{ 255, 100, 0, 255 });
        }

        if (comboBarVal > 0.0f) {
            DrawRectangleRounded({ 35.0f, 60.0f, 150.0f, 10.0f }, 0.4f, 6, Color{ 50, 50, 50, 255 });
            float barW = (comboBarVal / 100.0f) * 150.0f;
            DrawRectangleRounded({ 35.0f, 60.0f, barW, 10.0f }, 0.4f, 6, Color{ 255, 200, 0, 255 });
        }

        if (currentState == GameState::STAGE_CLEAR) {
            DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Color{ 0, 40, 20, 190 });
            const char* m1 = "STAGE CLEAR! TOWER COMPLETE!";
            const char* m2 = "Tap Screen / Space for Next Stage";
            DrawText(m1, SCREEN_WIDTH / 2 - MeasureText(m1, 24) / 2, SCREEN_HEIGHT / 2 - 30, 24, GOLD);
            DrawText(m2, SCREEN_WIDTH / 2 - MeasureText(m2, 18) / 2, SCREEN_HEIGHT / 2 + 30, 18, Color{ 0, 255, 150, 255 });
        }

        if (currentState == GameState::GAME_OVER) {
            DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Color{ 40, 0, 0, 190 });
            const char* goTxt = "GAME OVER";
            std::string scoreStr = "Reached Floor: " + std::to_string(stageLevel);
            const char* retryTxt = "Tap Screen / Space to Retry";

            DrawText(goTxt, SCREEN_WIDTH / 2 - MeasureText(goTxt, 38) / 2, SCREEN_HEIGHT / 2 - 60, 38, Color{ 255, 80, 80, 255 });
            DrawText(scoreStr.c_str(), SCREEN_WIDTH / 2 - MeasureText(scoreStr.c_str(), 18) / 2, SCREEN_HEIGHT / 2, 18, WHITE);
            DrawText(retryTxt, SCREEN_WIDTH / 2 - MeasureText(retryTxt, 18) / 2, SCREEN_HEIGHT / 2 + 60, 18, Color{ 0, 255, 150, 255 });
        }

        EndDrawing();
    }

    void HandlePointerDown(Vector2 pos) {
        pointerActive = true;
        pointerPos = pos;

        if (currentState == GameState::PLAYING) {
            if (CheckCollisionPointRec(pos, btnJump)) {
                player.Jump(audio, *this);
            }
        } else if (currentState == GameState::MENU) {
            if (CheckCollisionPointRec(pos, startBtn)) {
                StartGame(false);
            }
        } else if (currentState == GameState::STAGE_CLEAR) {
            currentStageIdx++;
            StartGame(true);
        } else if (currentState == GameState::GAME_OVER) {
            StartGame(false);
        }
    }

    void HandleInput() {
        keyLeft = IsKeyDown(KEY_LEFT);
        keyRight = IsKeyDown(KEY_RIGHT);

        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_UP)) {
            if (currentState == GameState::PLAYING) {
                player.Jump(audio, *this);
            } else if (currentState == GameState::STAGE_CLEAR) {
                currentStageIdx++;
                StartGame(true);
            } else if (currentState == GameState::GAME_OVER) {
                StartGame(false);
            }
        }

        // الماوس
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            HandlePointerDown(GetMousePosition());
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            pointerActive = true;
            pointerPos = GetMousePosition();
        } else if (GetTouchPointCount() == 0) {
            pointerActive = false;
        }

        // اللمس (موبايل / شاشة لمس)
        int touchCount = GetTouchPointCount();
        if (touchCount > 0) {
            Vector2 tPos = GetTouchPosition(0);
            if (!pointerActive) {
                HandlePointerDown(tPos);
            } else {
                pointerPos = tPos;
            }
        }
    }

    void Run() {
        SetConfigFlags(FLAG_MSAA_4X_HINT);
        InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Icy Tower - C++ Raylib Edition");
        SetTargetFPS(TARGET_FPS);

        while (!WindowShouldClose()) {
            audio.Update();
            HandleInput();

            if (currentState == GameState::PLAYING) {
                UpdateGame();
            }

            Draw();
        }

        CloseWindow();
    }
};

void Player::Update(bool left, bool right, ProceduralAudio& audio, IcyTowerGame& game) {
    prevY = y;
    float accel = 0.9f;
    float maxSpeed = 12.0f;
    float friction = 0.86f;

    if (left && !right) {
        vx -= accel;
        facingRight = false;
    } else if (right && !left) {
        vx += accel;
        facingRight = true;
    } else {
        vx *= friction;
        if (std::fabs(vx) < 0.1f) vx = 0.0f;
    }

    vx = std::max(-maxSpeed, std::min(maxSpeed, vx));
    x += vx;

    if (x < WALL_WIDTH) {
        x = WALL_WIDTH;
        if (std::fabs(vx) > 4.0f) {
            vx = std::fabs(vx) * 1.15f;
            facingRight = true;
            wallBounced = true;
            game.TriggerShake(6);
            game.AddParticles(x, y + 20.0f, WHITE);
            audio.sfxBounce.Trigger(WaveType::TRIANGLE, 180.0f, 0.08f, 0.2f);
        } else {
            vx *= -0.4f;
        }
    } else if (x > SCREEN_WIDTH - width - WALL_WIDTH) {
        x = SCREEN_WIDTH - width - WALL_WIDTH;
        if (std::fabs(vx) > 4.0f) {
            vx = -std::fabs(vx) * 1.15f;
            facingRight = false;
            wallBounced = true;
            game.TriggerShake(6);
            game.AddParticles(x + width, y + 20.0f, WHITE);
            audio.sfxBounce.Trigger(WaveType::TRIANGLE, 180.0f, 0.08f, 0.2f);
        } else {
            vx *= -0.4f;
        }
    }

    vy = std::min(22.0f, vy + 0.62f);
    y += vy;

    if (isFlipping) {
        rotation += facingRight ? 36.0f : -36.0f;
        if (std::fabs(rotation) >= 360.0f) {
            rotation = 0.0f;
            isFlipping = false;
        }
    } else {
        rotation = 0.0f;
    }
}

void Player::Jump(ProceduralAudio& audio, IcyTowerGame& game) {
    if (onGround) {
        float speedBonus = std::fabs(vx) * 0.9f;

        if (wallBounced || std::fabs(vx) > 7.0f) {
            vy = -(17.5f + speedBonus);
            isFlipping = true;
            game.TriggerShake(8);
            game.AddParticles(x + 18.0f, y + 50.0f, Color{ 255, 220, 100, 255 });
            audio.sfxSuperJump.Trigger(WaveType::SQUARE, 450.0f, 0.2f, 0.22f);
        } else {
            vy = -(15.0f + speedBonus);
            if (std::fabs(vx) > 5.0f) {
                isFlipping = true;
            }
            game.AddParticles(x + 18.0f, y + 50.0f, Color{ 200, 200, 200, 255 });
            audio.sfxJump.Trigger(WaveType::SQUARE, 300.0f, 0.12f, 0.2f);
        }

        onGround = false;
        wallBounced = false;
    }
}

void Player::Draw(float cameraY) const {
    float drawY = y - cameraY;
    float cx = x + width / 2.0f;
    float cy = drawY + height / 2.0f;

    // رسم الشخصية على RenderTexture لتطبيق الدوران بدقة حول المركز
    RenderTexture2D spriteTex = LoadRenderTexture(static_cast<int>(width), static_cast<int>(height));
    BeginTextureMode(spriteTex);
    ClearBackground(BLANK);

    // الأحذية البيضاء
    DrawRectangle(4, 46, 12, 6, WHITE);
    DrawRectangle(20, 46, 12, 6, WHITE);
    // البنطال
    DrawRectangle(7, 32, 22, 15, PANTS_DARK);
    // الجاكيت الأزرق
    DrawRectangle(3, 16, 30, 18, JACKET_BLUE);
    // التيشيرت الأسود
    DrawRectangle(13, 17, 10, 17, TSHIRT_BLACK);
    // الوجه
    DrawEllipse(18, 12, 9, 9, SKIN_COLOR);
    // العين
    int eyeX = facingRight ? 22 : 12;
    DrawRectangle(eyeX, 10, 3, 3, BLACK);
    // الكاب
    DrawRectangle(8, 3, 20, 6, CAP_COLOR);
    int peakX = facingRight ? 26 : 10;
    DrawEllipse(peakX, 9, 6, 2, CAP_COLOR);

    EndTextureMode();

    Rectangle srcRec = { 0.0f, 0.0f, width, -height };
    Rectangle dstRec = { cx, cy, width, height };
    Vector2 origin = { width / 2.0f, height / 2.0f };

    DrawTexturePro(spriteTex.texture, srcRec, dstRec, origin, rotation, WHITE);
    UnloadRenderTexture(spriteTex);
}

int main() {
    IcyTowerGame game;
    game.Run();
    return 0;
}