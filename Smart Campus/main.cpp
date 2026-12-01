#include <raylib.h>

#define RAYGUI_IMPLEMENTATION
#include <raygui.h>

#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <tuple>
#include <ctime>
#include <cctype>
#include <map>
#include <stdexcept>
#include <type_traits>
#include <vector>
#include <mariadb/mysql.h>

using namespace std;

#include "load_env.hpp"
#include "linked_list.hpp"
#include "struct.hpp"
#include "database.hpp"
#include "login.hpp"
#include "room.hpp"
#include "booking.hpp"

// ==========================================
// 8. RAYLIB UI LAYER
// ==========================================
enum AppScreen {
    SCREEN_LOGIN = 0,
    SCREEN_DASHBOARD
};

enum DashboardTab {
    TAB_BOOK_ROOM = 0,
    TAB_MY_BOOKINGS
};

enum LoginBox {
    BOX_NONE = 0,
    BOX_EMAIL,
    BOX_PASSWORD
};

enum StudentInputField {
    FIELD_NONE = 0,
    FIELD_STUDENT_NAME,
    FIELD_STUDENT_ID
};

namespace CampusUI {

enum class BookingMode {
    ByDate = 0,
    BySlot
};

struct UserSession {
    char email[64];
    bool isLoggedIn;
    bool dbConnected;
    int studentId;
};

struct RoomCardData {
    int id;
    char type[32];
    char code[16];
    char name[32];
    int capacity;
    bool isOccupied;
    int selectedDateIdx;
    int selectedSlotIdx;
};

constexpr int ROOM_TEXTURE_COUNT = 3;
constexpr int ROOM_COUNT = 10;

const char* GetRoomImagePath(int textureIndex) {
    if (textureIndex == 0) return "Hall.png";
    if (textureIndex == 1) return "Lab.png";
    if (textureIndex == 2) return "Theory.png";
    return "";
}

int GetRoomTextureIndex(const char* roomType) {
    if (strcmp(roomType, "Conference Hall") == 0) return 0;
    if (strcmp(roomType, "Computer Lab") == 0) return 1;
    if (strcmp(roomType, "Classroom") == 0) return 2;
    return -1;
}

const char* InferRoomNameFromCode(const char* code, const char* roomType) {
    if (code != nullptr) {
        if (strcmp(code, "F101") == 0) return "Cosmo Hall";
        if (strcmp(code, "F202") == 0) return "Jupiter Room";
        if (strcmp(code, "F105") == 0) return "Unicorn Room";
    }
    return roomType != nullptr && roomType[0] != '\0' ? roomType : "Room";
}

void DrawRoomSchematic(int textureIndex, Rectangle box, const Texture2D roomTextures[ROOM_TEXTURE_COUNT], Font customFont) {
    DrawRectangleRec(box, (Color){ 238, 242, 247, 255 });
    DrawRectangleLinesEx(box, 1.5f, (Color){ 185, 195, 210, 255 });

    if (textureIndex >= 0 && textureIndex < ROOM_TEXTURE_COUNT && roomTextures[textureIndex].id > 0) {
        Texture2D tex = roomTextures[textureIndex];

        float scaleX = box.width / (float)tex.width;
        float scaleY = box.height / (float)tex.height;
        float scale = (scaleX < scaleY) ? scaleX : scaleY;

        float drawW = tex.width * scale;
        float drawH = tex.height * scale;
        Rectangle dest = {
            box.x + (box.width - drawW) * 0.5f,
            box.y + (box.height - drawH) * 0.5f,
            drawW,
            drawH
        };
        Rectangle source = { 0.0f, 0.0f, (float)tex.width, (float)tex.height };

        DrawTexturePro(tex, source, dest, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    } else {
        DrawTextEx(customFont, "No Image", (Vector2){ box.x + 56, box.y + 44 }, 14, 1, GRAY);
    }
}

void BuildDateTimeRange(const char* dateStr, const char* slotStr, DateTime& outStart, DateTime& outEnd) {
    int y = 2026, m = 11, d = 23;
    sscanf(dateStr, "%d-%d-%d", &y, &m, &d);

    int sh = 8, sm = 0, eh = 17, em = 0;
    if (strcmp(slotStr, "All Day") != 0) {
        int eHour12 = 0, eMin = 0;
        if (sscanf(slotStr, "%d:%d - %d:%d", &sh, &sm, &eHour12, &eMin) == 4) {
            eh = eHour12;
            em = eMin;
            if (eh < sh && eh + 12 <= 17) {
                eh += 12;
            }
        }
    }

    outStart = DateTime(y, m, d, sh, sm, 0);
    outEnd   = DateTime(y, m, d, eh, em, 0);
}

AppScreen UpdateAndDrawLoginScreen(Font customFont, UserSession &outUser, Texture2D logoTex, LoginAccount* loginSvc) {
    const int screenWidth = 1000;

    static LoginBox activeBox = BOX_EMAIL;
    static char emailText[64] = "\0";
    static char passwordText[64] = "\0";
    static int emailLetterCount = 0;
    static int passwordLetterCount = 0;
    static char loginError[128] = "\0";

    Rectangle emailBoxBounds = { (float)screenWidth / 2 - 150, 350, 300, 40 };
    Rectangle passwordBoxBounds = { (float)screenWidth / 2 - 150, 430, 300, 40 };
    Rectangle submitButtonBounds = { (float)screenWidth / 2 - 150, 500, 300, 45 };

    Vector2 mousePoint = GetMousePosition();

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mousePoint, emailBoxBounds)) {
            activeBox = BOX_EMAIL;
        } else if (CheckCollisionPointRec(mousePoint, passwordBoxBounds)) {
            activeBox = BOX_PASSWORD;
        } else {
            activeBox = BOX_NONE;
        }
    }

    if (IsKeyPressed(KEY_TAB)) {
        activeBox = (activeBox == BOX_EMAIL) ? BOX_PASSWORD : BOX_EMAIL;
    }

    int key = GetCharPressed();
    while (key > 0) {
        if (key >= 32 && key <= 125) {
            if (activeBox == BOX_EMAIL && emailLetterCount < 63) {
                emailText[emailLetterCount++] = (char)key;
                emailText[emailLetterCount] = '\0';
            } else if (activeBox == BOX_PASSWORD && passwordLetterCount < 63) {
                passwordText[passwordLetterCount++] = (char)key;
                passwordText[passwordLetterCount] = '\0';
            }
        }
        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE)) {
        if (activeBox == BOX_EMAIL && emailLetterCount > 0) {
            emailText[--emailLetterCount] = '\0';
        } else if (activeBox == BOX_PASSWORD && passwordLetterCount > 0) {
            passwordText[--passwordLetterCount] = '\0';
        }
    }

    bool isClicked = CheckCollisionPointRec(mousePoint, submitButtonBounds) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (isClicked || IsKeyPressed(KEY_ENTER)) {
        bool authenticated = false;

        if (outUser.dbConnected && loginSvc != nullptr) {
            try {
                authenticated = loginSvc->login(string(emailText), string(passwordText));
                if (authenticated) {
                    outUser.studentId = loginSvc->getStudentId(string(emailText));
                }
                if (!authenticated) {
                    snprintf(loginError, sizeof(loginError), "Invalid campus email or password.");
                }
            } catch (const exception& ex) {
                authenticated = false;
                snprintf(loginError, sizeof(loginError), "Login error: %s", ex.what());
            }
        } else {
            authenticated = true;
        }

        if (authenticated) {
            loginError[0] = '\0';
            strcpy(outUser.email, emailText);
            if (!outUser.dbConnected || loginSvc == nullptr) {
                outUser.studentId = 0;
            }
            outUser.isLoggedIn = true;
            return SCREEN_DASHBOARD;
        }
    }

    if (logoTex.id > 0) {
        float targetWidth = 80.0f;
        float scale = targetWidth / (float)logoTex.width;
        Vector2 pos = { (float)screenWidth / 2.0f - (logoTex.width * scale) / 2.0f, 105.0f };
        DrawTextureEx(logoTex, pos, 0.0f, scale, WHITE);
    }

    DrawTextEx(customFont, "CAMPUS SPACE BOOKER",
               (Vector2){ (float)(screenWidth / 2 - MeasureTextEx(customFont, "CAMPUS SPACE BOOKER", 26, 1).x / 2), 200 },
               26, 1, DARKBLUE);

    DrawTextEx(customFont, "Sign in with your student account",
               (Vector2){ (float)(screenWidth / 2 - MeasureTextEx(customFont, "Sign in with your student account", 16, 1).x / 2), 240 },
               16, 1, GRAY);

    DrawTextEx(customFont, "Campus Email", (Vector2){ emailBoxBounds.x, emailBoxBounds.y - 22 }, 14, 1, DARKGRAY);
    DrawRectangleRec(emailBoxBounds, LIGHTGRAY);
    DrawRectangleLinesEx(emailBoxBounds, 2, (activeBox == BOX_EMAIL) ? BLUE : GRAY);

    if (emailLetterCount == 0 && activeBox != BOX_EMAIL) {
        DrawTextEx(customFont, "student@university.edu", (Vector2){ emailBoxBounds.x + 10, emailBoxBounds.y + 10 }, 16, 1, GRAY);
    } else {
        DrawTextEx(customFont, emailText, (Vector2){ emailBoxBounds.x + 10, emailBoxBounds.y + 10 }, 16, 1, BLACK);
    }

    DrawTextEx(customFont, "Password", (Vector2){ passwordBoxBounds.x, passwordBoxBounds.y - 22 }, 14, 1, DARKGRAY);
    DrawRectangleRec(passwordBoxBounds, LIGHTGRAY);
    DrawRectangleLinesEx(passwordBoxBounds, 2, (activeBox == BOX_PASSWORD) ? BLUE : GRAY);

    if (passwordLetterCount == 0 && activeBox != BOX_PASSWORD) {
        DrawTextEx(customFont, "••••••••", (Vector2){ passwordBoxBounds.x + 10, passwordBoxBounds.y + 10 }, 16, 1, GRAY);
    } else {
        char maskedPassword[64] = "\0";
        for (int i = 0; i < passwordLetterCount; i++) {
            maskedPassword[i] = '*';
        }
        maskedPassword[passwordLetterCount] = '\0';
        DrawTextEx(customFont, maskedPassword, (Vector2){ passwordBoxBounds.x + 10, passwordBoxBounds.y + 12 }, 16, 1, BLACK);
    }

    bool isHovered = CheckCollisionPointRec(mousePoint, submitButtonBounds);
    DrawRectangleRec(submitButtonBounds, isHovered ? BLUE : DARKBLUE);

    Vector2 btnTextSize = MeasureTextEx(customFont, "SIGN IN", 18, 1);
    DrawTextEx(customFont, "SIGN IN",
               (Vector2){ submitButtonBounds.x + (submitButtonBounds.width / 2 - btnTextSize.x / 2), submitButtonBounds.y + 13 },
               18, 1, WHITE);

    if (loginError[0] != '\0') {
        DrawTextEx(customFont, loginError,
                   (Vector2){ (float)(screenWidth / 2 - MeasureTextEx(customFont, loginError, 13, 1).x / 2), 552 },
                   13, 1, RED);
    }

    const char* hintText = outUser.dbConnected
        ? "Press TAB to switch fields | Press ENTER to Submit (DB Connected)"
        : "Press TAB to switch fields | Press ENTER to Submit (Offline Fallback Mode)";
    DrawTextEx(customFont, hintText,
               (Vector2){ (float)(screenWidth / 2 - MeasureTextEx(customFont, hintText, 12, 1).x / 2), 575 },
               12, 1, DARKGRAY);

    return SCREEN_LOGIN;
}

AppScreen UpdateAndDrawDashboard(
    Font customFont,
    UserSession &currentUser,
    const Texture2D roomTextures[ROOM_TEXTURE_COUNT],
    RoomList* roomListSvc,
    Booking* bookingSvc
) {
    const int screenWidth = 1000;
    const int screenHeight = 1000;
    constexpr int DATE_COUNT = 5;
    constexpr int SLOT_COUNT = 5;
    const char* dates[DATE_COUNT] = { "2026-11-23", "2026-11-24", "2026-11-25", "2026-11-26", "2026-11-27" };
    const char* slots[SLOT_COUNT] = { "08:00 - 9:30", "9:50 - 11:20", "12:10 - 13:40", "13:50 - 15:20", "15:30 - 17:00" };

    static DashboardTab currentTab = TAB_BOOK_ROOM;
    static int selectedCardIdx = 0;
    static char statusBanner[160] = "Pick a Date or Time Slot independently and confirm.";

    static float scrollY = 0.0f;
    const float viewTop = 185.0f;
    const float viewHeight = 755.0f;
    const float scrollSpeed = 45.0f;

    static bool showStudentModal = false;
    static int pendingRoomIdx = -1;
    static BookingMode pendingMode = BookingMode::ByDate;
    static StudentInputField activeField = FIELD_STUDENT_NAME;
    static char studentNameInput[64] = "";
    static char studentIdInput[32] = "";
    static int nameLen = 0;
    static int idLen = 0;

    static bool initializedRooms = false;
    static RoomCardData rooms[ROOM_COUNT] = {
        { 1,  "Conference Hall", "F101", "Cosmo Hall",   150, false, 0, 0 },
        { 2,  "Classroom",       "E203", "Classroom",     60, false, 0, 1 },
        { 3,  "Computer Lab",    "A005", "Computer Lab",  35, true,  0, 2 },
        { 4,  "Conference Hall", "F202", "Jupiter Room",   75, false, 0, 0 },
        { 5,  "Classroom",       "E103", "Classroom",      60, true,  0, 0 },
        { 6,  "Classroom",       "E105", "Classroom",      60, true,  0, 0 },
        { 7,  "Computer Lab",    "A103", "Computer Lab",  30, true,  0, 0 },
        { 8,  "Conference Hall", "F105", "Unicorn Room",   45, true,  0, 0 },
        { 9,  "Classroom",       "E113", "Classroom",      60, true,  0, 0 },
        { 10, "Computer Lab",    "A207", "Computer Lab",  30, true,  0, 0 }
    };

    if (!initializedRooms) {
        if (currentUser.dbConnected && roomListSvc != nullptr) {
            LinkList<Room>& dbRooms = roomListSvc->getRooms();
            int i = 0;
            for (auto itr = dbRooms.begin(); itr != dbRooms.end() && i < ROOM_COUNT; ++itr, ++i) {
                strncpy(rooms[i].code, itr->roomCode.c_str(), sizeof(rooms[i].code) - 1);
                rooms[i].code[sizeof(rooms[i].code) - 1] = '\0';
                strncpy(rooms[i].type, itr->roomType.c_str(), sizeof(rooms[i].type) - 1);
                rooms[i].type[sizeof(rooms[i].type) - 1] = '\0';
                rooms[i].capacity = itr->capacity;
                strncpy(rooms[i].name, InferRoomNameFromCode(rooms[i].code, rooms[i].type), sizeof(rooms[i].name) - 1);
                rooms[i].name[sizeof(rooms[i].name) - 1] = '\0';
                rooms[i].isOccupied = false;
            }
        }
        initializedRooms = true;
    }

    static LinkList<Reservation> offlineBookings;
    static int nextOfflineReservationId = -1;
    vector<Reservation*> bookings;
    LinkList<Reservation>& allBookings =
        currentUser.dbConnected && bookingSvc != nullptr
            ? bookingSvc->getBookings()
            : offlineBookings;
    for (auto itr = allBookings.begin(); itr != allBookings.end(); ++itr) {
        bool active = itr->procedure == "Created" || itr->procedure == "Delay" || itr->procedure == "Check in";
        if (active && currentUser.studentId > 0 && itr->studentId == currentUser.studentId) {
            bookings.push_back(&*itr);
        }
    }
    const int bookingCount = static_cast<int>(bookings.size());

    Vector2 mousePoint = GetMousePosition();

    char displayName[64];
    int i = 0;
    while (currentUser.email[i] != '\0' && currentUser.email[i] != '@' && i < 63) {
        displayName[i] = currentUser.email[i];
        i++;
    }
    displayName[i] = '\0';
    if (displayName[0] == '\0') {
        strcpy(displayName, "Student");
    }

    // --- TOP HEADER BAR ---
    DrawRectangle(0, 0, screenWidth, 70, WHITE);
    DrawLine(0, 70, screenWidth, 70, LIGHTGRAY);

    DrawTextEx(customFont, "CAMPUS SPACE BOOKER", (Vector2){ 40, 22 }, 22, 1, DARKBLUE);
    DrawTextEx(customFont, TextFormat("Student: %s", displayName), (Vector2){ 620, 26 }, 15, 1, DARKGRAY);

    Rectangle logoutBtn = { 870, 18, 90, 34 };
    bool hoverLogout = !showStudentModal && CheckCollisionPointRec(mousePoint, logoutBtn);
    DrawRectangleRec(logoutBtn, hoverLogout ? RED : (Color){ 200, 45, 45, 255 });
    DrawTextEx(customFont, "Log Out", (Vector2){ logoutBtn.x + 16, logoutBtn.y + 9 }, 14, 1, WHITE);

    if (!showStudentModal && ((hoverLogout && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE))) {
        currentUser.isLoggedIn = false;
        currentUser.studentId = 0;
        scrollY = 0.0f;
        return SCREEN_LOGIN;
    }

    // --- TAB NAVIGATION ---
    Rectangle tab1Btn = { 40, 90, 180, 38 };
    Rectangle tab2Btn = { 230, 90, 200, 38 };

    if (!showStudentModal) {
        if (CheckCollisionPointRec(mousePoint, tab1Btn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (currentTab != TAB_BOOK_ROOM) {
                currentTab = TAB_BOOK_ROOM;
                scrollY = 0.0f;
            }
        }
        if (CheckCollisionPointRec(mousePoint, tab2Btn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (currentTab != TAB_MY_BOOKINGS) {
                currentTab = TAB_MY_BOOKINGS;
                scrollY = 0.0f;
            }
        }
    }

    DrawRectangleRec(tab1Btn, (currentTab == TAB_BOOK_ROOM) ? DARKBLUE : LIGHTGRAY);
    DrawTextEx(customFont, "Book Room (Grid)", (Vector2){ tab1Btn.x + 22, tab1Btn.y + 11 }, 15, 1, (currentTab == TAB_BOOK_ROOM) ? WHITE : DARKGRAY);

    DrawRectangleRec(tab2Btn, (currentTab == TAB_MY_BOOKINGS) ? DARKBLUE : LIGHTGRAY);
    DrawTextEx(customFont, TextFormat("My Bookings (%d)", bookingCount), (Vector2){ tab2Btn.x + 28, tab2Btn.y + 11 }, 15, 1, (currentTab == TAB_MY_BOOKINGS) ? WHITE : DARKGRAY);

    // Status Banner
    DrawRectangle(40, 142, 920, 34, (Color){ 232, 240, 254, 255 });
    DrawRectangleLines(40, 142, 920, 34, (Color){ 180, 205, 245, 255 });
    DrawTextEx(customFont, statusBanner, (Vector2){ 55, 151 }, 14, 1, DARKBLUE);

    // --- SCROLL INPUT & CLAMPING ---
    const float cardW = 448.0f;
    const float cardH = 355.0f;
    const float startX = 40.0f;
    const float startY = 195.0f;
    const float gap = 24.0f;

    float contentHeight = 0.0f;
    if (currentTab == TAB_BOOK_ROOM) {
        const int numCols = 2;
        const int numRows = (ROOM_COUNT + numCols - 1) / numCols;
        contentHeight = (numRows > 0) ? (numRows * cardH + (numRows - 1) * gap) : 0.0f;
    } else {
        contentHeight = (bookingCount > 0) ? (bookingCount * 88.0f) : 60.0f;
    }

    if (!showStudentModal) {
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) {
            scrollY -= wheel * scrollSpeed;
        }
    }

    float maxScroll = contentHeight - viewHeight;
    if (maxScroll < 0.0f) maxScroll = 0.0f;
    if (scrollY < 0.0f) scrollY = 0.0f;
    if (scrollY > maxScroll) scrollY = maxScroll;

    Vector2 scrolledMouse = { mousePoint.x, mousePoint.y + scrollY };
    bool insideView = CheckCollisionPointRec(mousePoint, { 0, viewTop, (float)screenWidth, viewHeight });

    BeginScissorMode(0, (int)viewTop, screenWidth, (int)viewHeight);

    // --- TAB 1: ROOM + BOOKING GRID ---
    if (currentTab == TAB_BOOK_ROOM) {
        if (!showStudentModal && IsKeyPressed(KEY_TAB)) {
            selectedCardIdx = (selectedCardIdx + 1) % ROOM_COUNT;
        }

        for (int idx = 0; idx < ROOM_COUNT; idx++) {
            int col = idx % 2;
            int row = idx / 2;
            float cardY = startY + row * (cardH + gap) - scrollY;
            Rectangle card = { startX + col * (cardW + gap), cardY, cardW, cardH };

            if (!showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, card) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                selectedCardIdx = idx;
            }

            DrawRectangleRec(card, WHITE);
            DrawRectangleLinesEx(card, (selectedCardIdx == idx) ? 2.5f : 1.5f, (selectedCardIdx == idx) ? BLUE : LIGHTGRAY);

            DrawTextEx(customFont, TextFormat("%s - %s", rooms[idx].code, rooms[idx].name), (Vector2){ card.x + 16, card.y + 14 }, 16, 1, DARKBLUE);

            Rectangle badge = { card.x + cardW - 108, card.y + 12, 92, 24 };
            DrawRectangleRec(badge, rooms[idx].isOccupied ? (Color){ 254, 226, 226, 255 } : (Color){ 220, 252, 231, 255 });
            DrawTextEx(customFont, rooms[idx].isOccupied ? "OCCUPIED" : "AVAILABLE",
                       (Vector2){ badge.x + 10, badge.y + 5 }, 11, 1,
                       rooms[idx].isOccupied ? RED : DARKGREEN);

            Rectangle picBox = { card.x + 16, card.y + 48, 180, 105 };
            int textureIdx = GetRoomTextureIndex(rooms[idx].type);
            DrawRoomSchematic(textureIdx, picBox, roomTextures, customFont);
            DrawTextEx(customFont, TextFormat("Capacity: %d Students", rooms[idx].capacity), (Vector2){ card.x + 16, card.y + 160 }, 13, 1, DARKGRAY);
            DrawTextEx(customFont, TextFormat("Type: %s", rooms[idx].type), (Vector2){ card.x + 16, card.y + 180 }, 12, 1, GRAY);

            float infoX = card.x + 210;
            DrawTextEx(customFont, "Booking Date:", (Vector2){ infoX, card.y + 46 }, 13, 1, DARKGRAY);
            Rectangle dateBtn = { infoX, card.y + 65, 220, 32 };
            DrawRectangleRec(dateBtn, LIGHTGRAY);
            DrawRectangleLines(dateBtn.x, dateBtn.y, dateBtn.width, dateBtn.height, GRAY);
            DrawTextEx(customFont, TextFormat("%s [Cycle]", dates[rooms[idx].selectedDateIdx]), (Vector2){ dateBtn.x + 10, dateBtn.y + 8 }, 13, 1, BLACK);

            if (!showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, dateBtn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                rooms[idx].selectedDateIdx = (rooms[idx].selectedDateIdx + 1) % DATE_COUNT;
            }

            DrawTextEx(customFont, "Time Slot:", (Vector2){ infoX, card.y + 106 }, 13, 1, DARKGRAY);
            Rectangle slotBtn = { infoX, card.y + 125, 220, 32 };
            DrawRectangleRec(slotBtn, LIGHTGRAY);
            DrawRectangleLines(slotBtn.x, slotBtn.y, slotBtn.width, slotBtn.height, GRAY);
            DrawTextEx(customFont, TextFormat("%s [Cycle]", slots[rooms[idx].selectedSlotIdx]), (Vector2){ slotBtn.x + 10, slotBtn.y + 8 }, 13, 1, BLACK);

            if (!showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, slotBtn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                rooms[idx].selectedSlotIdx = (rooms[idx].selectedSlotIdx + 1) % SLOT_COUNT;
            }

            bool canBook = !rooms[idx].isOccupied;
            Rectangle bookDateBtn = { card.x + 16, card.y + cardH - 54, (cardW - 44) * 0.5f, 38 };
            Rectangle bookSlotBtn = { card.x + 16 + (cardW - 44) * 0.5f + 12, card.y + cardH - 54, (cardW - 44) * 0.5f, 38 };

            bool hoverDateBook = !showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, bookDateBtn);
            bool hoverSlotBook = !showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, bookSlotBtn);

            DrawRectangleRec(bookDateBtn, canBook ? (hoverDateBook ? BLUE : DARKBLUE) : GRAY);
            const char* dateLabel = canBook ? "Book Date" : "Occupied";
            Vector2 dLblSize = MeasureTextEx(customFont, dateLabel, 14, 1);
            DrawTextEx(customFont, dateLabel,
                       (Vector2){ bookDateBtn.x + (bookDateBtn.width / 2 - dLblSize.x / 2), bookDateBtn.y + 12 },
                       14, 1, WHITE);

            DrawRectangleRec(bookSlotBtn, canBook ? (hoverSlotBook ? BLUE : (Color){ 30, 90, 150, 255 }) : GRAY);
            const char* slotLabel = canBook ? "Book Slot" : "Occupied";
            Vector2 sLblSize = MeasureTextEx(customFont, slotLabel, 14, 1);
            DrawTextEx(customFont, slotLabel,
                       (Vector2){ bookSlotBtn.x + (bookSlotBtn.width / 2 - sLblSize.x / 2), bookSlotBtn.y + 12 },
                       14, 1, WHITE);

            bool triggerDateBook = !showStudentModal && (
                (canBook && hoverDateBook && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ||
                (canBook && selectedCardIdx == idx && IsKeyPressed(KEY_ENTER))
            );
            bool triggerSlotBook = !showStudentModal && canBook && hoverSlotBook && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

            if (triggerDateBook || triggerSlotBook) {
                pendingRoomIdx = idx;
                pendingMode = triggerSlotBook ? BookingMode::BySlot : BookingMode::ByDate;
                showStudentModal = true;
                activeField = FIELD_STUDENT_NAME;

                strcpy(studentNameInput, displayName);
                nameLen = (int)strlen(studentNameInput);
                if (currentUser.studentId > 0) {
                    snprintf(studentIdInput, sizeof(studentIdInput), "%d", currentUser.studentId);
                    idLen = static_cast<int>(strlen(studentIdInput));
                } else {
                    studentIdInput[0] = '\0';
                    idLen = 0;
                }
            }
        }
    }
    // --- TAB 2: MY BOOKINGS ---
    else {
        float rowY = 195.0f;

        if (bookingCount == 0) {
            DrawTextEx(customFont, "No active reservations. Switch to 'Book Room (Grid)' to reserve a space.",
                       (Vector2){ 40, 220.0f - scrollY }, 16, 1, GRAY);
        }

        for (int b = 0; b < bookingCount; b++) {
            float drawY = rowY - scrollY;
            Rectangle rowBox = { 40, drawY, 920, 74 };
            DrawRectangleRec(rowBox, WHITE);
            DrawRectangleLinesEx(rowBox, 1.5f, LIGHTGRAY);

            Reservation& booking = *bookings[b];
            bool checkedIn = booking.procedure == "Check in";
            DrawTextEx(customFont, TextFormat("%s - %s", booking.roomCode.c_str(), booking.purpose.c_str()),
                       (Vector2){ rowBox.x + 20, rowBox.y + 14 }, 17, 1, DARKBLUE);
            DrawTextEx(customFont,
                       TextFormat("Date: %04d-%02d-%02d | %02d:%02d - %02d:%02d | Student ID: %d",
                                  booking.startTime.year, booking.startTime.month, booking.startTime.day,
                                  booking.startTime.hour, booking.startTime.minute,
                                  booking.endTime.hour, booking.endTime.minute, booking.studentId),
                       (Vector2){ rowBox.x + 20, rowBox.y + 42 }, 14, 1, DARKGRAY);

            Rectangle stPill = { rowBox.x + 480, rowBox.y + 22, 120, 30 };
            DrawRectangleRec(stPill, checkedIn ? (Color){ 220, 252, 231, 255 } : (Color){ 254, 243, 199, 255 });
            DrawTextEx(customFont, checkedIn ? "CHECKED IN" : "RESERVED",
                       (Vector2){ stPill.x + 14, stPill.y + 8 }, 13, 1,
                       checkedIn ? DARKGREEN : ORANGE);

            Rectangle actionBtn = { rowBox.x + 620, rowBox.y + 19, 140, 36 };
            bool hoverAct = !showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, actionBtn);
            DrawRectangleRec(actionBtn, hoverAct ? BLUE : DARKBLUE);
            DrawTextEx(customFont, checkedIn ? "Check Out" : "Check In",
                       (Vector2){ actionBtn.x + 32, actionBtn.y + 10 }, 14, 1, WHITE);

            if (hoverAct && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (!checkedIn) {
                    if (currentUser.dbConnected && bookingSvc != nullptr && booking.id > 0) {
                        try {
                            bookingSvc->updateBookingStatus(booking.id, ProcedureStatus::CheckIn);
                        } catch (const exception& ex) {
                            snprintf(statusBanner, sizeof(statusBanner), "%s", ex.what());
                            continue;
                        }
                    } else {
                        booking.procedure = "Check in";
                    }
                    snprintf(statusBanner, sizeof(statusBanner), "Checked in to %s.", booking.roomCode.c_str());
                } else {
                    if (currentUser.dbConnected && bookingSvc != nullptr && booking.id > 0) {
                        try {
                            bookingSvc->updateBookingStatus(booking.id, ProcedureStatus::CheckOut);
                        } catch (const exception& ex) {
                            snprintf(statusBanner, sizeof(statusBanner), "%s", ex.what());
                            continue;
                        }
                    } else {
                        booking.procedure = "Check out";
                    }
                    for (int r = 0; r < ROOM_COUNT; r++) {
                        if (strcmp(rooms[r].code, booking.roomCode.c_str()) == 0) {
                            rooms[r].isOccupied = false;
                        }
                    }
                    snprintf(statusBanner, sizeof(statusBanner), "Checked out of %s. Room is now available.", booking.roomCode.c_str());
                    rowY += 88.0f;
                    continue;
                }
            }

            Rectangle cancelBtn = { rowBox.x + 775, rowBox.y + 19, 125, 36 };
            bool hoverCancel = !showStudentModal && insideView && CheckCollisionPointRec(scrolledMouse, cancelBtn);
            DrawRectangleRec(cancelBtn, hoverCancel ? RED : (Color){ 200, 45, 45, 255 });
            DrawTextEx(customFont, "Cancel", (Vector2){ cancelBtn.x + 36, cancelBtn.y + 10 }, 14, 1, WHITE);

            if (hoverCancel && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (currentUser.dbConnected && bookingSvc != nullptr && booking.id > 0) {
                    try {
                        bookingSvc->updateBookingStatus(booking.id, ProcedureStatus::Cancel);
                    } catch (const exception& ex) {
                        snprintf(statusBanner, sizeof(statusBanner), "%s", ex.what());
                        continue;
                    }
                } else {
                    booking.procedure = "Cancel";
                }
                for (int r = 0; r < ROOM_COUNT; r++) {
                    if (strcmp(rooms[r].code, booking.roomCode.c_str()) == 0) rooms[r].isOccupied = false;
                }
                snprintf(statusBanner, sizeof(statusBanner), "Cancelled booking for %s.", booking.roomCode.c_str());
                rowY += 88.0f;
                continue;
            }

            rowY += 88.0f;
        }
    }

    EndScissorMode();

    // --- SCROLLBAR INDICATOR ---
    if (maxScroll > 0.0f) {
        float trackX = 972.0f;
        float trackY = viewTop;
        float trackW = 10.0f;
        float trackH = viewHeight;

        float thumbH = (viewHeight / contentHeight) * trackH;
        if (thumbH < 30.0f) thumbH = 30.0f;
        float thumbY = trackY + (scrollY / maxScroll) * (trackH - thumbH);

        DrawRectangleRounded({ trackX, trackY, trackW, trackH }, 0.4f, 6, LIGHTGRAY);
        DrawRectangleRounded({ trackX, thumbY, trackW, thumbH }, 0.4f, 6, DARKGRAY);
    }

    // --- STUDENT INFO MODAL OVERLAY ---
    if (showStudentModal && pendingRoomIdx >= 0 && pendingRoomIdx < ROOM_COUNT) {
        DrawRectangle(0, 0, screenWidth, screenHeight, (Color){ 0, 0, 0, 120 });

        Rectangle modal = { 260, 290, 480, 320 };
        DrawRectangleRec(modal, WHITE);
        DrawRectangleLinesEx(modal, 2.0f, DARKBLUE);

        const char* selectionSummary = (pendingMode == BookingMode::ByDate)
            ? dates[rooms[pendingRoomIdx].selectedDateIdx]
            : slots[rooms[pendingRoomIdx].selectedSlotIdx];

        DrawTextEx(customFont,
                   TextFormat("Student Info - %s (%s)", rooms[pendingRoomIdx].code, selectionSummary),
                   (Vector2){ modal.x + 24, modal.y + 20 }, 18, 1, DARKBLUE);

        Rectangle nameBox = { modal.x + 24, modal.y + 85, 432, 38 };
        Rectangle idBox   = { modal.x + 24, modal.y + 160, 432, 38 };
        Rectangle confirmModalBtn = { modal.x + 24, modal.y + 235, 206, 44 };
        Rectangle cancelModalBtn  = { modal.x + 250, modal.y + 235, 206, 44 };

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mousePoint, nameBox)) activeField = FIELD_STUDENT_NAME;
            else if (currentUser.studentId == 0 && CheckCollisionPointRec(mousePoint, idBox)) activeField = FIELD_STUDENT_ID;
        }
        if (IsKeyPressed(KEY_TAB)) {
            activeField = (activeField == FIELD_STUDENT_NAME || currentUser.studentId > 0)
                ? FIELD_STUDENT_ID
                : FIELD_STUDENT_NAME;
            if (currentUser.studentId > 0) activeField = FIELD_STUDENT_NAME;
        }

        int ch = GetCharPressed();
        while (ch > 0) {
            if (ch >= 32 && ch <= 125) {
                if (activeField == FIELD_STUDENT_NAME && nameLen < 63) {
                    studentNameInput[nameLen++] = (char)ch;
                    studentNameInput[nameLen] = '\0';
                } else if (currentUser.studentId == 0 && activeField == FIELD_STUDENT_ID && idLen < 31) {
                    studentIdInput[idLen++] = (char)ch;
                    studentIdInput[idLen] = '\0';
                }
            }
            ch = GetCharPressed();
        }

        if (IsKeyPressed(KEY_BACKSPACE)) {
            if (activeField == FIELD_STUDENT_NAME && nameLen > 0) {
                studentNameInput[--nameLen] = '\0';
            } else if (currentUser.studentId == 0 && activeField == FIELD_STUDENT_ID && idLen > 0) {
                studentIdInput[--idLen] = '\0';
            }
        }

        DrawTextEx(customFont, "Student Full Name:", (Vector2){ nameBox.x, nameBox.y - 22 }, 14, 1, DARKGRAY);
        DrawRectangleRec(nameBox, LIGHTGRAY);
        DrawRectangleLinesEx(nameBox, 2, (activeField == FIELD_STUDENT_NAME) ? BLUE : GRAY);
        DrawTextEx(customFont, studentNameInput, (Vector2){ nameBox.x + 10, nameBox.y + 10 }, 15, 1, BLACK);

        DrawTextEx(customFont, currentUser.studentId > 0 ? "Student ID (account):" : "Student ID:",
                   (Vector2){ idBox.x, idBox.y - 22 }, 14, 1, DARKGRAY);
        DrawRectangleRec(idBox, LIGHTGRAY);
        DrawRectangleLinesEx(idBox, 2, (currentUser.studentId == 0 && activeField == FIELD_STUDENT_ID) ? BLUE : GRAY);
        DrawTextEx(customFont, studentIdInput, (Vector2){ idBox.x + 10, idBox.y + 10 }, 15, 1, BLACK);

        DrawRectangleRec(confirmModalBtn, DARKBLUE);
        DrawTextEx(customFont, "Submit Booking", (Vector2){ confirmModalBtn.x + 42, confirmModalBtn.y + 12 }, 15, 1, WHITE);

        DrawRectangleRec(cancelModalBtn, (Color){ 200, 45, 45, 255 });
        DrawTextEx(customFont, "Cancel", (Vector2){ cancelModalBtn.x + 76, cancelModalBtn.y + 12 }, 15, 1, WHITE);

        bool submitted = CheckCollisionPointRec(mousePoint, confirmModalBtn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        bool cancelled = CheckCollisionPointRec(mousePoint, cancelModalBtn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

        if (submitted) {
            int studentId = currentUser.studentId > 0 ? currentUser.studentId : atoi(studentIdInput);
            if (nameLen == 0 || studentId <= 0) {
                snprintf(statusBanner, sizeof(statusBanner), "Enter a student name and a valid Student ID.");
            } else {
                Reservation newBooking;
                const char* selectedDate = dates[rooms[pendingRoomIdx].selectedDateIdx];
                const char* selectedSlot = pendingMode == BookingMode::ByDate
                    ? "All Day"
                    : slots[rooms[pendingRoomIdx].selectedSlotIdx];
                BuildDateTimeRange(selectedDate, selectedSlot, newBooking.startTime, newBooking.endTime);
                newBooking.purpose = string("Campus Room Booking by ") + studentNameInput;
                newBooking.roomCode = rooms[pendingRoomIdx].code;
                newBooking.studentId = studentId;

                if (currentUser.dbConnected && bookingSvc != nullptr) {
                    try {
                        bookingSvc->addBooking(newBooking);
                    } catch (const exception& ex) {
                        snprintf(statusBanner, sizeof(statusBanner), "%s", ex.what());
                        showStudentModal = false;
                        pendingRoomIdx = -1;
                        return SCREEN_DASHBOARD;
                    }
                } else {
                    newBooking.id = nextOfflineReservationId--;
                    newBooking.createAt = DateTime::now();
                    newBooking.procedure = "Created";
                    offlineBookings.pushBack(newBooking);
                }

                if (currentUser.studentId == 0) currentUser.studentId = studentId;
                rooms[pendingRoomIdx].isOccupied = true;
                snprintf(statusBanner, sizeof(statusBanner), "Booked %s (%s) for %s!",
                         rooms[pendingRoomIdx].code, selectionSummary, studentNameInput);

                showStudentModal = false;
                pendingRoomIdx = -1;
            }
        } else if (cancelled) {
            showStudentModal = false;
            pendingRoomIdx = -1;
        }
    }

    DrawTextEx(customFont, "Shortcuts: [TAB] Cycle Card | [ENTER] Book Date | [ESC] Log Out | [Wheel] Scroll",
               (Vector2){ 40, 960 }, 13, 1, DARKGRAY);

    return SCREEN_DASHBOARD;
}

} // namespace CampusUI

// ==========================================
// 9. MAIN ENTRY POINT
// ==========================================
int main() {
    const int screenWidth = 1000;
    const int screenHeight = 1000;

    InitWindow(screenWidth, screenHeight, "Smart Campus App");

    Font customFont = LoadFontEx("Poppins-BlackItalic.ttf", 32, 0, 250);
    SetTextureFilter(customFont.texture, TEXTURE_FILTER_BILINEAR);

    Texture2D loginLogo = LoadTexture("assets/campus_logo.png");
    if (loginLogo.id > 0) {
        SetTextureFilter(loginLogo, TEXTURE_FILTER_BILINEAR);
    }

    Texture2D roomTextures[CampusUI::ROOM_TEXTURE_COUNT];
    for (int r = 0; r < CampusUI::ROOM_TEXTURE_COUNT; r++) {
        roomTextures[r] = LoadTexture(CampusUI::GetRoomImagePath(r));
        if (roomTextures[r].id > 0) {
            SetTextureFilter(roomTextures[r], TEXTURE_FILTER_BILINEAR);
        }
    }

    Database* dbPtr = nullptr;
    LoginAccount* loginPtr = nullptr;
    RoomList* roomListPtr = nullptr;
    Booking* bookingPtr = nullptr;
    bool dbConnected = false;

    try {
        map<string, string> env = load_env(".env");
        string host = env.count("DB_HOST") ? env["DB_HOST"] : "127.0.0.1";
        string user = env.count("DB_USER") ? env["DB_USER"] : "root";
        string pass = env.count("DB_PASS") ? env["DB_PASS"] : "";
        string name = env.count("DB_NAME") ? env["DB_NAME"] : "campus_booking";
        int port    = env.count("DB_PORT") ? stoi(env["DB_PORT"]) : 3306;

        dbPtr = new Database(host.c_str(), user.c_str(), pass.c_str(), name.c_str(), port);
        loginPtr = new LoginAccount(*dbPtr);
        roomListPtr = new RoomList(*dbPtr);
        bookingPtr = new Booking(*dbPtr);
        dbConnected = true;
    } catch (const exception& ex) {
        cerr << "Database connection warning: " << ex.what() << endl;
        dbConnected = false;
    }

    AppScreen currentScreen = SCREEN_LOGIN;
    CampusUI::UserSession currentUser = { "", false, dbConnected, 0 };

    SetTargetFPS(60);
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground((Color){ 243, 244, 246, 255 });

        if (currentScreen == SCREEN_LOGIN) {
            currentScreen = CampusUI::UpdateAndDrawLoginScreen(customFont, currentUser, loginLogo, loginPtr);
        } else if (currentScreen == SCREEN_DASHBOARD) {
            currentScreen = CampusUI::UpdateAndDrawDashboard(customFont, currentUser, roomTextures, roomListPtr, bookingPtr);
        }

        EndDrawing();
    }

    delete bookingPtr;
    delete roomListPtr;
    delete loginPtr;
    delete dbPtr;

    for (int r = 0; r < CampusUI::ROOM_TEXTURE_COUNT; r++) {
        UnloadTexture(roomTextures[r]);
    }
    UnloadTexture(loginLogo);
    UnloadFont(customFont);
    CloseWindow();

    return 0;
}
