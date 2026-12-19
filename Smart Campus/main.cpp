#include <raylib.h>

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

constexpr int ROOM_TEXTURE_COUNT = 3;


int recognizeRoomType(const Room& room) {
    if (room.type == "Conference Hall") return 0; // Hall.png
    if (room.type == "Computer Lab")    return 1; // Lab.png
    if (room.type == "Classroom")       return 2; // Theory.png
    if (room.type == "Meeting Room")    return 1; // or index 1 / 2 as preferred
    return -1;
}



const char* GetRoomImagePath(int textureIndex) {
    if (textureIndex == 0) return "Hall.png";
    if (textureIndex == 1) return "Lab.png";
    if (textureIndex == 2) return "Theory.png";
    return "";
}


const Room* FindRoomByCode(const vector<Room>* rooms, const string& code) {
    if (!rooms) return nullptr;
    for (const Room& r : *rooms) {
        if (r.roomCode == code) return &r;
    }
    return nullptr;
}


// === [ADDED] 1. Search string helpers (lowercase + strip optional "room " prefix) ===
static string ToLowerCopy(const string& s) {
    string out = s;
    for (char& ch : out) {
        ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

static string NormalizeRoomQuery(const char* raw) {
    string q = ToLowerCopy(raw ? raw : "");
    const string prefix = "room ";
    if (q.rfind(prefix, 0) == 0) {
        q.erase(0, prefix.size());
    }
    while (!q.empty() && isspace(static_cast<unsigned char>(q.front()))) q.erase(q.begin());
    while (!q.empty() && isspace(static_cast<unsigned char>(q.back()))) q.pop_back();
    return q;
}
// === [END ADDED 1] ===

// === [ADDED] Dashboard icon bundle & safe tint-aware draw helper ===
struct DashboardIcons {
    Texture2D search;
    Texture2D logout;
    Texture2D booking;
    Texture2D myBooking;
};

static void DrawIconFitted(Texture2D tex, Rectangle bounds, Color tint = WHITE) {
    if (tex.id <= 0) return;
    float scaleX = bounds.width / (float)tex.width;
    float scaleY = bounds.height / (float)tex.height;
    float scale = (scaleX < scaleY) ? scaleX : scaleY;
    float w = tex.width * scale;
    float h = tex.height * scale;
    Rectangle src = { 0.0f, 0.0f, (float)tex.width, (float)tex.height };
    Rectangle dst = {
        bounds.x + (bounds.width - w) * 0.5f,
        bounds.y + (bounds.height - h) * 0.5f,
        w,
        h
    };
    DrawTexturePro(tex, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
}
// === [END ADDED] ===

//1.Lisinh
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
//2.Tola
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

// [DATE-CTIME] Add helper to format today + dayOffset (0 = today, 1 = tomorrow, ...)
static string FormatDateFromToday(int dayOffset) {
    time_t now = time(nullptr);
    tm tmBuf{};
#if defined(_WIN32)
    localtime_s(&tmBuf, &now);
#else
    localtime_r(&now, &tmBuf);
#endif
    tmBuf.tm_mday += dayOffset;
    tmBuf.tm_isdst = -1;
    mktime(&tmBuf);

    char buf[16];
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tmBuf);
    return string(buf);
}
//3.Lisinh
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
        DrawTextEx(customFont, "��������", (Vector2){ passwordBoxBounds.x + 10, passwordBoxBounds.y + 10 }, 16, 1, GRAY);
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
//4.Tola
AppScreen UpdateAndDrawDashboard(
    Font customFont,
    UserSession &currentUser,
    const Texture2D roomTextures[ROOM_TEXTURE_COUNT],
    RoomList* roomListSvc,
    Booking* bookingSvc,
    const DashboardIcons& icons = {}
) {
    const int screenWidth = 1000;
    const int screenHeight = 1000;
    constexpr int SLOT_COUNT = 5;
    const char* slots[SLOT_COUNT] = { "08:00 - 9:30", "9:50 - 11:20", "12:10 - 13:40", "13:50 - 15:20", "15:30 - 17:00" };

    static DashboardTab currentTab = TAB_BOOK_ROOM;
    static int selectedCardIdx = 0;
    static char statusBanner[160] = "Pick a Date or Time Slot independently and confirm.";

    // === [ADDED] 2. Search bar state variables ===
    static bool searchActive = false;
    static char roomSearchInput[32] = "";
    static int searchLen = 0;
    // === [END ADDED 2] ===

    //Scrolling View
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

    LinkList<Room>* dbRooms = currentUser.dbConnected && roomListSvc != nullptr
        ? &roomListSvc->getRooms()
        : nullptr;
    const int roomCount = dbRooms != nullptr ? dbRooms->getSize() : 0;
    static vector<bool> roomOccupied;
    static vector<int> selectedSlotIndices;

    // [DATE-CTIME] Replace fixed date array & index vector with day offsets from today
    constexpr int MAX_DATE_OFFSET = 30;
    static vector<int> selectedDateOffsets;
    selectedDateOffsets.resize(roomCount, 0);

    roomOccupied.resize(roomCount, false);
    selectedSlotIndices.resize(roomCount, 0);
    //Check the current range whether selectedCardIdx inside range 0 to roomCount - 1
    if (selectedCardIdx >= roomCount) {
        if (roomCount > 0) {
            selectedCardIdx = roomCount - 1;
        }else {
            selectedCardIdx = 0;
        }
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
    for (int i = 0; displayName[i] != '\0'; i++) {
        if (displayName[i] == '.') {
            displayName[i] = ' ';
        }
    }

    // --- TOP HEADER BAR ---
    DrawRectangle(0, 0, screenWidth, 70, WHITE);
    DrawLine(0, 70, screenWidth, 70, LIGHTGRAY);

    DrawTextEx(customFont, "CAMPUS SPACE BOOKER", (Vector2){ 40, 22 }, 22, 1, DARKBLUE);
    DrawTextEx(customFont, TextFormat("Student: %s", displayName), (Vector2){ 620, 26 }, 15, 1, DARKGRAY);

    Rectangle logoutBtn = { 870, 18, 90, 34 };
    bool hoverLogout = !showStudentModal && CheckCollisionPointRec(mousePoint, logoutBtn);
    DrawRectangleRec(logoutBtn, hoverLogout ? RED : (Color){ 200, 45, 45, 255 });
    //With icon
    DrawIconFitted(icons.logout, { logoutBtn.x + 8, logoutBtn.y + 8, 18, 18 }, WHITE);
    DrawTextEx(customFont, "Log Out", (Vector2){ logoutBtn.x + 30, logoutBtn.y + 9 }, 14, 1, WHITE);

    if (!showStudentModal && ((hoverLogout && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE))) {
        currentUser.isLoggedIn = false;
        currentUser.studentId = 0;
        scrollY = 0.0f;
        return SCREEN_LOGIN;
    }

    // --- TAB NAVIGATION ---
    Rectangle tab1Btn = { 40, 90, 180, 38 };
    Rectangle tab2Btn = { 230, 90, 200, 38 };
    

    // === [ADDED] 3. Search box & Clear button on the top tab row ===
    Rectangle searchTabBox   = { 442, 90, 434, 38 };
    Rectangle clearSearchBtn = { 884, 90, 76,  38 };

    if (!showStudentModal && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mousePoint, tab1Btn)) {
            if (currentTab != TAB_BOOK_ROOM) {
                currentTab = TAB_BOOK_ROOM;
                scrollY = 0.0f;
            }
            searchActive = false;
        } else if (CheckCollisionPointRec(mousePoint, tab2Btn)) {
            if (currentTab != TAB_MY_BOOKINGS) {
                currentTab = TAB_MY_BOOKINGS;
                scrollY = 0.0f;
            }
            searchActive = false;
        } else if (CheckCollisionPointRec(mousePoint, searchTabBox)) {
            searchActive = true;
            currentTab = TAB_BOOK_ROOM;
            scrollY = 0.0f;
        } else if (CheckCollisionPointRec(mousePoint, clearSearchBtn)) {
            roomSearchInput[0] = '\0';
            searchLen = 0;
            scrollY = 0.0f;
            searchActive = false;
        } else {
            searchActive = false;
        }
    }

    if (!showStudentModal && searchActive) {
        int k = GetCharPressed();
        while (k > 0) {
            if (k >= 32 && k <= 125 && searchLen < 31) {
                roomSearchInput[searchLen++] = static_cast<char>(k);
                roomSearchInput[searchLen] = '\0';
                scrollY = 0.0f;
            }
            k = GetCharPressed();
        }
        if (IsKeyPressed(KEY_BACKSPACE) && searchLen > 0) {
            roomSearchInput[--searchLen] = '\0';
            scrollY = 0.0f;
        }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_TAB)) {
            searchActive = false;
        }
    }
    // === [END ADDED 3] ===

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

    bool tab1Active = (currentTab == TAB_BOOK_ROOM);
    DrawRectangleRec(tab1Btn, tab1Active ? DARKBLUE : LIGHTGRAY);
    DrawIconFitted(icons.booking, { tab1Btn.x + 10, tab1Btn.y + 9, 20, 20 }, tab1Active ? WHITE : DARKGRAY);
    DrawTextEx(customFont, "Book Room (Grid)", (Vector2){ tab1Btn.x + 35, tab1Btn.y + 11 }, 14, 1, tab1Active ? WHITE : DARKGRAY);

    bool tab2Active = (currentTab == TAB_MY_BOOKINGS);
    DrawRectangleRec(tab2Btn, tab2Active ? DARKBLUE : LIGHTGRAY);
    DrawIconFitted(icons.myBooking, { tab2Btn.x + 10, tab2Btn.y + 9, 20, 20 }, tab2Active ? WHITE : DARKGRAY);
    DrawTextEx(customFont, TextFormat("My Bookings (%d)", bookingCount), (Vector2){ tab2Btn.x + 35, tab2Btn.y + 11 }, 14, 1, tab2Active ? WHITE : DARKGRAY);

    // === [ADDED] 4. Draw inline search box & Clear button ===
    DrawRectangleRec(searchTabBox, WHITE);
    DrawRectangleLinesEx(searchTabBox, searchActive ? 2.0f : 1.5f, searchActive ? BLUE : GRAY);
    DrawIconFitted(icons.search, { searchTabBox.x + 10, searchTabBox.y + 9, 20, 20 }, DARKGRAY);
    DrawTextEx(
        customFont,
        searchLen > 0 ? roomSearchInput : "Search room (e.g. A201)...",
        (Vector2){ searchTabBox.x + 36, searchTabBox.y + 10 },
        14,
        1,
        searchLen > 0 ? BLACK : GRAY
    );

    DrawRectangleRec(clearSearchBtn, LIGHTGRAY);
    DrawRectangleLinesEx(clearSearchBtn, 1.0f, GRAY);
    DrawTextEx(customFont, "Clear", (Vector2){ clearSearchBtn.x + 17, clearSearchBtn.y + 10 }, 14, 1, DARKGRAY);
    // === [END ADDED 4] ===

    // Status Banner
    DrawRectangle(40, 142, 920, 34, (Color){ 232, 240, 254, 255 });
    DrawRectangleLines(40, 142, 920, 34, (Color){ 180, 205, 245, 255 });
    DrawTextEx(customFont, statusBanner, (Vector2){ 55, 151 }, 14, 1, DARKBLUE);


    // === [ADDED] 5. Filter matching room indices by roomCode ===
    string roomQuery = NormalizeRoomQuery(roomSearchInput);
    vector<int> matchedRoomIndices;
    for (int rIdx = 0; rIdx < roomCount; rIdx++) {
        Room& r = dbRooms->at(rIdx);
        string codeLower = ToLowerCopy(r.roomCode);
        if (roomQuery.empty() || codeLower.find(roomQuery) != string::npos) {
            matchedRoomIndices.push_back(rIdx);
        }
    }
    const int matchedCount = static_cast<int>(matchedRoomIndices.size());
    // === [END ADDED 5] ===

    // --- SCROLL INPUT & CLAMPING ---
    const float cardW = 448.0f;
    const float cardH = 355.0f;
    const float startX = 40.0f;
    const float startY = 195.0f;
    const float gap = 24.0f;

    float contentHeight = 0.0f;
    if (currentTab == TAB_BOOK_ROOM) {
        const int numCols = 2;
        const int numRows = (roomCount + numCols - 1) / numCols;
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
        if (!showStudentModal && !searchActive && roomCount > 0 && IsKeyPressed(KEY_TAB)) {
            selectedCardIdx = (selectedCardIdx + 1) % roomCount;
        }

        if (roomCount == 0) {
            DrawTextEx(customFont, currentUser.dbConnected
                ? "No rooms found in the database."
                : "Connect to the database to load rooms.",
                (Vector2){ 40, 220.0f - scrollY }, 16, 1, GRAY);
        }else if(matchedCount == 0){
            // === [ADDED] message when no rooms match search ===
            DrawTextEx(customFont, TextFormat("No rooms match \"%s\".", roomSearchInput),
                (Vector2){ 40, 220.0f - scrollY }, 16, 1, GRAY);
        }

        for (int m = 0; m < matchedCount; m++) {
            int idx = matchedRoomIndices[m];
            Room& room = dbRooms->at(idx);

            //New code
            DateTime selStart, selEnd;
            
            // [DATE-CTIME] Compute real-time date string for this room's offset
            string currentDateStr = FormatDateFromToday(selectedDateOffsets[idx]);
            BuildDateTimeRange(currentDateStr.c_str(), slots[selectedSlotIndices[idx]], selStart, selEnd);

            

            bool occupied = false;
            for (auto itr = allBookings.begin(); itr != allBookings.end(); ++itr) {
                if (itr->roomCode != room.roomCode) continue;
                if (itr->procedure == "Cancel" || itr->procedure == "Check out") continue;
                if (!itr->startTime.isSameDay(selStart)) continue;
                if ((itr->startTime < selEnd) && (itr->endTime > selStart)) {
                    occupied = true;
                    break;
                }
            }
            roomOccupied[idx] = occupied;

            int col = m % 2;
            int row = m / 2;
            float cardY = startY + row * (cardH + gap) - scrollY;
            Rectangle card = { startX + col * (cardW + gap), cardY, cardW, cardH };

            //Control current room selection
            if (!showStudentModal && insideView && CheckCollisionPointRec(mousePoint, card) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                selectedCardIdx = idx;
            }

            DrawRectangleRec(card, WHITE);
            DrawRectangleLinesEx(card, (selectedCardIdx == idx) ? 2.5f : 1.5f, (selectedCardIdx == idx) ? BLUE : LIGHTGRAY);

            DrawTextEx(customFont, TextFormat("Room %s", room.roomCode.c_str()), (Vector2){ card.x + 16, card.y + 14 }, 16, 1, DARKBLUE);

            //Adding Room Info
            string roomType = room.type.empty() ? "Unknown" : room.type;
            DrawTextEx(
                customFont,
                TextFormat("Type: %s  |  Capacity: %d", roomType.c_str(), room.capacity),
                (Vector2){ card.x + 16, card.y + 175 },
                15,
                1,
                DARKGRAY
            );

            Rectangle badge = { card.x + cardW - 108, card.y + 12, 92, 24 };
            DrawRectangleRec(badge, roomOccupied[idx] ? (Color){ 254, 226, 226, 255 } : (Color){ 220, 252, 231, 255 });
            DrawTextEx(customFont, roomOccupied[idx] ? "OCCUPIED" : "AVAILABLE",
                       (Vector2){ badge.x + 10, badge.y + 5 }, 11, 1,
                       roomOccupied[idx] ? RED : DARKGREEN);

            Rectangle picBox = { card.x + 16, card.y + 48, 180, 105 };
            int texIdx = recognizeRoomType(room);
            DrawRoomSchematic(texIdx, picBox, roomTextures, customFont);
            

            float infoX = card.x + 210;
            DrawTextEx(customFont, "Booking Date:", (Vector2){ infoX, card.y + 46 }, 13, 1, DARKGRAY);
            Rectangle dateBox     = { infoX, card.y + 65, 152, 32 };
            Rectangle prevDateBtn = { infoX + 158, card.y + 65, 30, 32 };
            Rectangle nextDateBtn = { infoX + 190, card.y + 65, 30, 32 };

            DrawRectangleRec(dateBox, LIGHTGRAY);
            DrawRectangleLines(dateBox.x, dateBox.y, dateBox.width, dateBox.height, GRAY);
            
            // [DATE-CTIME] Draw live date & step offset with -- / ++
            DrawTextEx(customFont, currentDateStr.c_str(), (Vector2){ dateBox.x + 10, dateBox.y + 8 }, 13, 1, BLACK);

            bool canPrevDate = selectedDateOffsets[idx] > 0;
            bool canNextDate = selectedDateOffsets[idx] < MAX_DATE_OFFSET;  


            bool hoverPrevDate = !showStudentModal && insideView && canPrevDate && CheckCollisionPointRec(mousePoint, prevDateBtn);
            bool hoverNextDate = !showStudentModal && insideView && canNextDate && CheckCollisionPointRec(mousePoint, nextDateBtn);

            DrawRectangleRec(prevDateBtn, canPrevDate ? (hoverPrevDate ? BLUE : DARKBLUE) : LIGHTGRAY);
            DrawRectangleLines(prevDateBtn.x, prevDateBtn.y, prevDateBtn.width, prevDateBtn.height, GRAY);
            DrawTextEx(customFont, "<", (Vector2){ prevDateBtn.x + 10, prevDateBtn.y + 7 }, 15, 1, canPrevDate ? WHITE : GRAY);

            DrawRectangleRec(nextDateBtn, canNextDate ? (hoverNextDate ? BLUE : DARKBLUE) : LIGHTGRAY);
            DrawRectangleLines(nextDateBtn.x, nextDateBtn.y, nextDateBtn.width, nextDateBtn.height, GRAY);
            DrawTextEx(customFont, ">", (Vector2){ nextDateBtn.x + 10, nextDateBtn.y + 7 }, 15, 1, canNextDate ? WHITE : GRAY);

            //New Code
            if (hoverPrevDate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                selectedDateOffsets[idx]--;
            }
            if (hoverNextDate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                selectedDateOffsets[idx]++;
            }

            

           
            DrawTextEx(customFont, "Time Slot:", (Vector2){ infoX, card.y + 106 }, 13, 1, DARKGRAY);
            Rectangle slotBtn = { infoX, card.y + 125, 220, 32 };
            DrawRectangleRec(slotBtn, LIGHTGRAY);
            DrawRectangleLines(slotBtn.x, slotBtn.y, slotBtn.width, slotBtn.height, GRAY);
            DrawTextEx(customFont, TextFormat("%s [Cycle]", slots[selectedSlotIndices[idx]]), (Vector2){ slotBtn.x + 10, slotBtn.y + 8 }, 13, 1, BLACK);
            
            //Controlling timeslot to be in range
            if (!showStudentModal && insideView && CheckCollisionPointRec(mousePoint, slotBtn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                selectedSlotIndices[idx] = (selectedSlotIndices[idx] + 1) % SLOT_COUNT;
            }

            bool canBook = !roomOccupied[idx];
            Rectangle bookDateBtn = { card.x + 16, card.y + cardH - 54, (cardW - 44) * 0.5f, 38 };
            Rectangle bookSlotBtn = { card.x + 16 + (cardW - 44) * 0.5f + 12, card.y + cardH - 54, (cardW - 44) * 0.5f, 38 };

            bool hoverDateBook = !showStudentModal && insideView && CheckCollisionPointRec(mousePoint, bookDateBtn);
            bool hoverSlotBook = !showStudentModal && insideView && CheckCollisionPointRec(mousePoint, bookSlotBtn);

            //Check whether the room was already booked or not yet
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
            bool hoverAct = !showStudentModal && insideView && CheckCollisionPointRec(mousePoint, actionBtn);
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
                    for (int r = 0; r < roomCount; r++) {
                        if (dbRooms->at(r).roomCode == booking.roomCode) {
                            roomOccupied[r] = false;
                        }
                    }
                    snprintf(statusBanner, sizeof(statusBanner), "Checked out of %s. Room is now available.", booking.roomCode.c_str());
                    rowY += 88.0f;
                    continue;
                }
            }

            Rectangle cancelBtn = { rowBox.x + 775, rowBox.y + 19, 125, 36 };
            bool hoverCancel = !showStudentModal && insideView && CheckCollisionPointRec(mousePoint, cancelBtn);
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
                for (int r = 0; r < roomCount; r++) {
                    if (dbRooms->at(r).roomCode == booking.roomCode) roomOccupied[r] = false;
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
    if (showStudentModal && pendingRoomIdx >= 0 && pendingRoomIdx < roomCount) {
        DrawRectangle(0, 0, screenWidth, screenHeight, (Color){ 0, 0, 0, 120 });

        Rectangle modal = { 260, 290, 480, 320 };
        DrawRectangleRec(modal, WHITE);
        DrawRectangleLinesEx(modal, 2.0f, DARKBLUE);

        // [DATE-CTIME] Use real-time date from selectedDateOffsets for modal summary & booking
        string pendingDateStr = FormatDateFromToday(selectedDateOffsets[pendingRoomIdx]);
        const char* selectionSummary = (pendingMode == BookingMode::ByDate)
            ? pendingDateStr.c_str()
            : slots[selectedSlotIndices[pendingRoomIdx]];

        
        DrawTextEx(customFont,
                   TextFormat("Student Info - %s (%s)", dbRooms->at(pendingRoomIdx).roomCode.c_str(), selectionSummary),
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

                // [DATE-CTIME]
                const char* selectedDate = pendingDateStr.c_str();
                const char* selectedSlot = pendingMode == BookingMode::ByDate
                    ? "All Day"
                    : slots[selectedSlotIndices[pendingRoomIdx]];
                BuildDateTimeRange(selectedDate, selectedSlot, newBooking.startTime, newBooking.endTime);
                newBooking.purpose = string("Campus Room Booking by ") + studentNameInput;
                newBooking.roomCode = dbRooms->at(pendingRoomIdx).roomCode;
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
                roomOccupied[pendingRoomIdx] = true;
                snprintf(statusBanner, sizeof(statusBanner), "Booked %s (%s) for %s!",
                         dbRooms->at(pendingRoomIdx).roomCode.c_str(), selectionSummary, studentNameInput);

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

//5.Tola
int main() {
    const int screenWidth = 1000;
    const int screenHeight = 1000;

    

    InitWindow(screenWidth, screenHeight, "Smart Campus App");

    // === [ADDED] Load dashboard icons ===
    CampusUI::DashboardIcons dashIcons = {
        LoadTexture("search.png"),
        LoadTexture("logout.png"),
        LoadTexture("booking.png"),
        LoadTexture("mybooking.png")
    };
    Texture2D* iconList[4] = { &dashIcons.search, &dashIcons.logout, &dashIcons.booking, &dashIcons.myBooking };
    for (int k = 0; k < 4; k++) {
        if (iconList[k]->id > 0) SetTextureFilter(*iconList[k], TEXTURE_FILTER_BILINEAR);
    }
    // === [END ADDED] ===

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
        string host = env["HOST"];
        string user = env["USER"];
        string pass = env["PASSWORD"];
        string name = env["DB"];
        int port = stoi(env["PORT"]);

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
            currentScreen = CampusUI::UpdateAndDrawDashboard(customFont, currentUser, roomTextures, roomListPtr, bookingPtr, dashIcons);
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
    UnloadTexture(dashIcons.myBooking);
    UnloadTexture(dashIcons.booking);
    UnloadTexture(dashIcons.logout);
    UnloadTexture(dashIcons.search);
    CloseWindow();
    

    return 0;
}
