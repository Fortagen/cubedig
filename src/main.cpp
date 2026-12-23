#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <map>
#include <cmath>
using namespace geode::prelude;

constexpr int W = 60, H = 20;
constexpr float S = 20.f;      // block size
constexpr float PW = 14.f, PH = 26.f;

class DigLayer : public CCLayer {
    int m_map[W][H] = {};
    CCSprite* m_tiles[W][H] = {};
    Ref<CCTexture2D> m_tex[3];
    int m_inv[3] = {}, m_slot = 0;  // grass, dirt, stone
    CCLayerColor* m_slots[3] = {};
    CCLabelBMFont* m_counts[3] = {};
    CCNode* m_world = nullptr;
    CCLayerColor* m_player = nullptr;
    float m_x = 100, m_y = 220, m_vy = 0;
    bool m_ground = false, m_build = false;
    std::map<int, int> m_held;  // touch id -> button
    CCLabelBMFont* m_mode = nullptr;

    // 8x8 pixel texture made in code; row 0 is the top
    CCTexture2D* makeTexture(int type) {
        unsigned char data[8 * 8 * 4];
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
                int noise = (x * 37 + y * 91 + x * y * 13) % 31 - 15;
                int r = 135, g = 90, b = 50;  // dirt
                if (type == 1 && y < 2 + (x * 5) % 3) r = 70, g = 180, b = 70;
                if (type == 3) {
                    r = g = 115, b = 125;
                    if ((y == 3 && x < 5) || (y == 6 && x > 2)) noise -= 35;  // cracks
                }
                auto px = data + (y * 8 + x) * 4;
                px[0] = r + noise;
                px[1] = g + noise;
                px[2] = b + noise;
                px[3] = 255;
            }
        auto tex = new CCTexture2D();
        tex->initWithData(data, kCCTexture2DPixelFormat_RGBA8888, 8, 8, {8, 8});
        tex->setAliasTexParameters();  // keep pixels sharp
        tex->autorelease();
        return tex;
    }

    bool init() override {
        if (!CCLayer::init()) return false;
        auto win = CCDirector::get()->getWinSize();
        this->addChild(CCLayerColor::create({110, 180, 235, 255}));
        m_world = CCNode::create();
        this->addChild(m_world);
        for (int i = 0; i < 3; i++) m_tex[i] = makeTexture(i + 1);
        for (int x = 0; x < W; x++) {
            int top = 8 + static_cast<int>(std::round(std::sin(x * 0.3f) * 2));
            for (int y = 0; y <= top; y++)
                setTile(x, y, y == top ? 1 : (y > top - 3 ? 2 : 3));
        }
        m_player = CCLayerColor::create({255, 200, 40, 255}, PW, PH);
        m_world->addChild(m_player, 2);
        for (float ex : {3.f, 9.f}) {
            auto eye = CCLayerColor::create({40, 30, 30, 255}, 3, 4);
            eye->setPosition({ex, 17});
            m_player->addChild(eye);
        }

        const char* names[] = {"<", ">", "JUMP", "MODE", "EXIT"};
        for (int i = 0; i < 5; i++) {
            auto label = CCLabelBMFont::create(names[i], "bigFont.fnt");
            label->setScale(0.6f);
            label->setPosition(buttonPos(i));
            this->addChild(label, 5);
        }
        m_mode = CCLabelBMFont::create("DIG", "goldFont.fnt");
        m_mode->setPosition({win.width / 2, win.height - 20});
        this->addChild(m_mode, 5);

        for (int i = 0; i < 3; i++) {
            auto pos = slotPos(i);
            m_slots[i] = CCLayerColor::create({0, 0, 0, 120}, 36, 36);
            m_slots[i]->setPosition({pos.x - 18, pos.y - 18});
            this->addChild(m_slots[i], 4);
            auto icon = CCSprite::createWithTexture(m_tex[i]);
            icon->setScale(22 / icon->getContentSize().width);
            icon->setPosition(pos);
            this->addChild(icon, 5);
            m_counts[i] = CCLabelBMFont::create("0", "bigFont.fnt");
            m_counts[i]->setScale(0.35f);
            m_counts[i]->setPosition({pos.x + 9, pos.y - 11});
            this->addChild(m_counts[i], 6);
        }
        refreshInventory();

        this->setTouchMode(kCCTouchesOneByOne);
        this->setTouchEnabled(true);
        this->setKeypadEnabled(true);
        this->scheduleUpdate();
        return true;
    }

    CCPoint slotPos(int i) {
        auto win = CCDirector::get()->getWinSize();
        return {win.width / 2 + (i - 1) * 44, 30};
    }

    void refreshInventory() {
        for (int i = 0; i < 3; i++) {
            m_counts[i]->setString(std::to_string(m_inv[i]).c_str());
            m_slots[i]->setColor(i == m_slot ? ccColor3B{255, 210, 60} : ccColor3B{0, 0, 0});
        }
    }

    CCPoint buttonPos(int i) {
        auto win = CCDirector::get()->getWinSize();
        if (i == 0) return {40, 35};
        if (i == 1) return {110, 35};
        if (i == 2) return {win.width - 50, 35};
        if (i == 3) return {win.width - 50, 85};
        return {35, win.height - 20};
    }

    void setTile(int x, int y, int type) {
        if (m_tiles[x][y]) {
            m_tiles[x][y]->removeFromParent();
            m_tiles[x][y] = nullptr;
        }
        m_map[x][y] = type;
        if (!type) return;
        auto t = CCSprite::createWithTexture(m_tex[type - 1]);
        t->setAnchorPoint({0, 0});
        t->setScale(S / t->getContentSize().width);
        t->setPosition({x * S, y * S});
        m_world->addChild(t);
        m_tiles[x][y] = t;
    }

    bool solid(float px, float py) {
        if (px < 0 || px >= W * S || py < 0) return true;
        if (py >= H * S) return false;
        return m_map[static_cast<int>(px / S)][static_cast<int>(py / S)] != 0;
    }

    bool hits(float x, float y) {
        for (float dx : {0.f, PW})
            for (float dy : {0.f, PH / 2, PH})
                if (solid(x + dx, y + dy)) return true;
        return false;
    }

    bool holding(int b) {
        for (auto& [id, button] : m_held)
            if (button == b) return true;
        return false;
    }

    void update(float dt) override {
        dt = std::min(dt, 1.f / 30);
        float dx = (holding(1) - holding(0)) * 100 * dt;
        if (!hits(m_x + dx, m_y)) m_x += dx;
        if (holding(2) && m_ground) m_vy = 230;
        m_vy = std::max(m_vy - 700 * dt, -300.f);
        float ny = m_y + m_vy * dt;
        m_ground = false;
        if (!hits(m_x, ny)) m_y = ny;
        else {
            m_ground = m_vy < 0;
            m_vy = 0;
        }
        m_player->setPosition({m_x, m_y});
        auto win = CCDirector::get()->getWinSize();
        m_world->setPosition({win.width / 2 - m_x, win.height / 2 - m_y});
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        auto p = touch->getLocation();
        for (int i = 0; i < 5; i++) {
            if (ccpDistance(p, buttonPos(i)) > 30) continue;
            if (i == 3) {
                m_build = !m_build;
                m_mode->setString(m_build ? "BUILD" : "DIG");
            }
            else if (i == 4) keyBackClicked();
            else m_held[touch->getID()] = i;
            return true;
        }
        for (int i = 0; i < 3; i++) {
            if (ccpDistance(p, slotPos(i)) > 22) continue;
            m_slot = i;
            refreshInventory();
            return true;
        }
        auto w = ccpSub(p, m_world->getPosition());
        int x = static_cast<int>(std::floor(w.x / S));
        int y = static_cast<int>(std::floor(w.y / S));
        if (x < 0 || x >= W || y < 0 || y >= H) return true;
        if (ccpDistance(w, {m_x, m_y}) > 90) return true;  // reach
        if (!m_build && m_map[x][y]) {
            m_inv[m_map[x][y] - 1]++;
            setTile(x, y, 0);
        }
        else if (m_build && !m_map[x][y] && m_inv[m_slot] > 0) {
            setTile(x, y, m_slot + 1);
            if (hits(m_x, m_y)) setTile(x, y, 0);  // don't build inside the player
            else m_inv[m_slot]--;
        }
        refreshInventory();
        return true;
    }
    void ccTouchEnded(CCTouch* t, CCEvent*) override { m_held.erase(t->getID()); }
    void ccTouchCancelled(CCTouch* t, CCEvent*) override { m_held.erase(t->getID()); }

    void keyBackClicked() override {
        CCDirector::get()->popScene();
    }

public:
    static CCScene* scene() {
        auto layer = new DigLayer();
        layer->init();
        layer->autorelease();
        auto scene = CCScene::create();
        scene->addChild(layer);
        return scene;
    }
};

class $modify(CubeMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        auto win = CCDirector::get()->getWinSize();
        auto button = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("CubeDig"), this, menu_selector(CubeMenu::onDig));
        auto menu = CCMenu::create();
        menu->addChild(button);
        menu->setPosition({60, win.height / 2});
        this->addChild(menu);
        return true;
    }
    void onDig(CCObject*) {
        CCDirector::get()->pushScene(DigLayer::scene());
    }
};
