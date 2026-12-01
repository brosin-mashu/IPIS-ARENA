#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <time.h>
#include "net.h"
#include "game.h"
#include <stdio.h>
#include <string.h>

#define CLR     "\033[2J\033[H"
#define RESET   "\033[0m"
#define BOLD    "\033[1m"
#define DIM     "\033[90m"
#define RED     "\033[31m"
#define GREEN   "\033[32m"
#define YELLOW  "\033[33m"
#define CYAN    "\033[36m"
#define MAGENTA "\033[35m"

typedef struct {
    char p1_card[32];
    char p2_card[32];
    int p1_dmg;
    int p2_dmg;
} SlotResult;

typedef struct {
    int round;
    int active_player;
    int time_left;
    int can_type;
    int locked;

    int p1_hp, p2_hp;
    int ap;
    int energy_used, energy_max;

    char cards[5][32];
    int costs[5];
    int converted[5];
    int hand_count;

    int slots[3];
    int has_slots;
    char raw_selected[64];

    int in_result;
    SlotResult result_slots[3];
    int result_slot_count;
    int winding_up;
    int result_done;
    int res_hp_before[2], res_hp_after[2];
    int res_ap_before[2], res_ap_after[2];

    char last_result[6][80];
    int last_result_count;

    int game_over;
    char ending[96];
    char notice[96];
} UiState;

static const char *card_color(const char *name) {
    if (strstr(name, "Baygon"))     return MAGENTA;
    if (strstr(name, "Layog") || strstr(name, "layog"))   return YELLOW;
    if (strstr(name, "Kagat") || strstr(name, "kagat"))   return RED;
    if (strstr(name, "Sagang") || strstr(name, "sagang")) return CYAN;
    if (strstr(name, "Dulag") || strstr(name, "dulag"))   return GREEN;
    return RESET;
}

static const char *card_desc(const char *name) {
    if (strstr(name, "Baygon"))
        return "5 damage through defense";
    if (strstr(name, "Layog") || strstr(name, "layog"))
        return "10 damage; blocked by Sagang or countered by Dulag";
    if (strstr(name, "Kagat") || strstr(name, "kagat"))
        return "5 damage; blocked by Sagang, cannot be dodged";
    if (strstr(name, "Sagang") || strstr(name, "sagang"))
        return "Blocks Kagat/Layog; does not deal damage";
    if (strstr(name, "Dulag") || strstr(name, "dulag"))
        return "Dodges Layog and counters for 5; cannot dodge Kagat";
    return "";
}

static const char *const *card_sprite(const char *name, int is_p2, int is_ko) {
    static const char *const IDLE_P1[4] = {
        "          \\  /   ",
        "    _..---(oo)   ",
        " .-'  _  _ |||   ",
        "'~-._/| /| /|\\   "
    };
    static const char *const IDLE_P2[4] = {
        "   \\  /          ",
        "   (oo)---.._    ",
        "   ||| _  _  '-. ",
        "   /|\\ |\\ |\\_.-~'"
    };
    static const char *const KAGAT_P1[4] = {
        "          \\  /   ",
        "    _..---(><)=< ",
        " .-'  _  _ |||  ^",
        "'~-._/|  \\ |\\ \\   "
    };
    static const char *const KAGAT_P2[4] = {
        "   \\  /          ",
        " >=(><)---.._    ",
        "^  ||| _  _  '-. ",
        "   / /| /  |\\_.-~'"
    };
    static const char *const LAYOG_P1[4] = {
        "     .-.   \\  /  ",
        "    /   \\--(><)=<",
        "   '---' _ |||  ^",
        "       /|  \\ |\\ \\"
    };
    static const char *const LAYOG_P2[4] = {
        "  \\  /   .-.     ",
        ">=(><)--/   \\    ",
        "^  ||| _ '---'   ",
        "/ /| /  |\\       "
    };
    static const char *const SAGANG_P1[4] = {
        "       \\ /  .--. ",
        "   _..-(oo) |==| ",
        ".-'  _  _ | |==| ",
        "'~-./|/|/|/ '--' "
    };
    static const char *const SAGANG_P2[4] = {
        " .--.  \\ /       ",
        " |==| (oo)-.._   ",
        " |==| | _  _  '-.",
        " '--' \\|\\|\\|\\.-~'"
    };
    static const char *const DULAG_P1[4] = {
        "  <<    \\  /     ",
        " << _..-(oo)--==O",
        "  .-' _ |||  /   ",
        " '~-./|  |\\      "
    };
    static const char *const DULAG_P2[4] = {
        "     \\  /    >>  ",
        "O==--(oo)-.._ >> ",
        "   \\  ||| _ '-.  ",
        "      /|  |\\.-~' "
    };
    static const char *const ULTI_P1[4] = {
        "        * \\  / * ",
        "   ~_..---(@@)==<",
        "~.-'  #  # |||  ^",
        "'~-._/|  \\ |\\ \\ *"
    };
    static const char *const ULTI_P2[4] = {
        " * \\  / *        ",
        ">==(@@)---.._~   ",
        "^  ||| #  #  '-.~",
        "* / /| /  |\\_.-~'"
    };
    static const char *const KO_P1[4] = {
        "    /| /| /|     ",
        " .-'  _  _  '-.  ",
        "'~-._(xx)---.._  ",
        "     /  \\        "
    };
    static const char *const KO_P2[4] = {
        "     |\\ |\\ |\\    ",
        "  .-'  _  _  '-. ",
        "  _..---(xx)_.-~'",
        "        /  \\     "
    };

    if (is_ko) return is_p2 ? KO_P2 : KO_P1;
    if (name) {
        if (strstr(name, "Baygon"))     return is_p2 ? ULTI_P2   : ULTI_P1;
        if (strstr(name, "Layog") || strstr(name, "layog"))   return is_p2 ? LAYOG_P2  : LAYOG_P1;
        if (strstr(name, "Kagat") || strstr(name, "kagat"))   return is_p2 ? KAGAT_P2  : KAGAT_P1;
        if (strstr(name, "Sagang") || strstr(name, "sagang")) return is_p2 ? SAGANG_P2 : SAGANG_P1;
        if (strstr(name, "Dulag") || strstr(name, "dulag"))   return is_p2 ? DULAG_P2  : DULAG_P1;
    }
    return is_p2 ? IDLE_P2 : IDLE_P1;
}

static void format_slot_outcome(const SlotResult *sr, char *out, size_t out_sz, const char **color) {
    int p1_sagang = (strstr(sr->p1_card, "Sagang") || strstr(sr->p1_card, "sagang"));
    int p2_sagang = (strstr(sr->p2_card, "Sagang") || strstr(sr->p2_card, "sagang"));
    int p1_dulag  = (strstr(sr->p1_card, "Dulag")  || strstr(sr->p1_card, "dulag"));
    int p2_dulag  = (strstr(sr->p2_card, "Dulag")  || strstr(sr->p2_card, "dulag"));
    int p1_baygon = strcmp(sr->p1_card, "Baygon") == 0;
    int p2_baygon = strcmp(sr->p2_card, "Baygon") == 0;
    int p1_layog  = (strstr(sr->p1_card, "Layog")  || strstr(sr->p1_card, "layog"));
    int p2_layog  = (strstr(sr->p2_card, "Layog")  || strstr(sr->p2_card, "layog"));

    if (sr->p1_dmg == 0 && sr->p2_dmg == 0) {
        if ((p1_sagang && strstr(sr->p2_card, "Kagat")) ||
            (p2_sagang && strstr(sr->p1_card, "Kagat"))) {
            snprintf(out, out_sz, "Blocked! (0)");
            *color = CYAN;
        } else {
            snprintf(out, out_sz, "No damage (0)");
            *color = DIM;
        }
    } else if (sr->p1_dmg > 0 && sr->p2_dmg > 0) {
        if (sr->p1_dmg == sr->p2_dmg)
            snprintf(out, out_sz, "Clash! -%d HP", sr->p1_dmg);
        else
            snprintf(out, out_sz, "Trade! P1-%d P2-%d", sr->p1_dmg, sr->p2_dmg);
        *color = YELLOW;
    } else if (sr->p1_dmg > 0) {
        if (p2_dulag && p1_layog)
            snprintf(out, out_sz, "Dodge! P1 -%d HP", sr->p1_dmg);
        else if (p2_baygon && (p1_sagang || p1_dulag))
            snprintf(out, out_sz, "Pierced! P1 -%d HP", sr->p1_dmg);
        else
            snprintf(out, out_sz, "Hit! P1 -%d HP", sr->p1_dmg);
        *color = RED;
    } else {
        if (p1_dulag && p2_layog)
            snprintf(out, out_sz, "Dodge! P2 -%d HP", sr->p2_dmg);
        else if (p1_baygon && (p2_sagang || p2_dulag))
            snprintf(out, out_sz, "Pierced! P2 -%d HP", sr->p2_dmg);
        else
            snprintf(out, out_sz, "Hit! P2 -%d HP", sr->p2_dmg);
        *color = GREEN;
    }
}

static void print_stat_footer_row(const char *label, int hp_before, int hp_after,
                                  int ap_before, int ap_after) {
    char hp_str[64];
    int diff = hp_after - hp_before;
    if (diff < 0)
        snprintf(hp_str, sizeof(hp_str), "%s HP: %2d -> %2d (%d)", label, hp_before, hp_after, diff);
    else if (diff > 0)
        snprintf(hp_str, sizeof(hp_str), "%s HP: %2d -> %2d (+%d)", label, hp_before, hp_after, diff);
    else
        snprintf(hp_str, sizeof(hp_str), "%s HP: %2d -> %2d (0)", label, hp_before, hp_after);

    if (ap_after >= 2) {
        printf("| %-24s | AP: %d -> %d  " BOLD MAGENTA "[BAYGON READY!]" RESET "                               |\n",
               hp_str, ap_before, ap_after);
    } else {
        printf("| %-24s | AP: %d -> %d                                              |\n",
               hp_str, ap_before, ap_after);
    }
}

#include "combat_animation.h"

static void print_hp_bar(int hp, int max_hp) {
    int filled = (hp * 10) / max_hp;
    if (filled < 0) filled = 0;
    if (filled > 10) filled = 10;
    const char *c = (hp > 25) ? GREEN : (hp > 12 ? YELLOW : RED);

    printf("[%s", c);
    for (int i = 0; i < 10; i++) putchar(i < filled ? '#' : '-');
    printf("%s] %2d/%d", RESET, hp, max_hp);
}

/* The cursor stays immediately after the three-character timer field. */
static void print_seconds(int seconds) {
    printf("%s%2ds%s", seconds <= 5 ? RED : YELLOW, seconds, RESET);
    fflush(stdout);
}

static void draw_ui(const UiState *ui) {
    if (ui->in_result) {
        printf("\033[H");
        draw_result_box(ui);
        if (ui->game_over) {
            printf("\n " BOLD GREEN "%s" RESET "\n", ui->ending);
            printf("======================================================================================\n");
        }
        if (ui->notice[0]) {
            printf("\n %s> %s%s\n", YELLOW, ui->notice, RESET);
        }
        printf("\033[J");
        fflush(stdout);
        return;
    }

    printf(CLR);
    printf("======================================================================================\n");
    if (ui->round == 0) {
        printf(" IPIS ARENA  |  Connected as Player 2\n");
        printf("======================================================================================\n");
        if (ui->notice[0]) printf("\n %s\n", ui->notice);
        fflush(stdout);
        return;
    }

    printf(" ROUND %d\n", ui->round);
    printf("--------------------------------------------------------------------------------------\n");
    printf(" P1 (Opp): ");
    print_hp_bar(ui->p1_hp, 50);
    printf("\n P2 (You): ");
    print_hp_bar(ui->p2_hp, 50);
    printf("  |  AP: %s%d/2%s  |  Energy: %s%d/%d%s\n",
           ui->ap >= 2 ? BOLD MAGENTA : RESET, ui->ap, RESET,
           CYAN, ui->energy_max - ui->energy_used, ui->energy_max, RESET);
    printf("======================================================================================\n\n");

    if (!ui->can_type && !ui->locked && ui->hand_count == 0) {
        printf(" Waiting for Player %d to lock in their plan...\n", ui->active_player);
    } else {
        printf(" YOUR HAND:\n");
        printf("  #  | Card               | Cost | Description\n");
        printf(" ----+--------------------+------+----------------------------------------------------\n");
        for (int i = 0; i < ui->hand_count; i++) {
            int rem = ui->energy_max - ui->energy_used;
            int affordable = (ui->costs[i] <= rem);
            const char *c = affordable ? card_color(ui->cards[i]) : DIM;
            const char *desc_c = affordable ? RESET : DIM;
            printf(" [%d] | %s%-18s%s |  %dE  | %s%s%s%s\n",
                   i + 1, c, ui->cards[i], RESET, ui->costs[i],
                   desc_c, card_desc(ui->cards[i]), RESET,
                   ui->converted[i] ? GREEN " *" RESET : "");
        }

        printf("\n QUEUED SLOTS:\n  ");
        if (ui->has_slots) {
            for (int i = 0; i < 3; i++) {
                int s = ui->slots[i];
                if (s >= 1 && s <= ui->hand_count) {
                    const char *name = ui->cards[s - 1];
                    printf("Slot %d: [%s%s%s]  ", i + 1, card_color(name), name, RESET);
                } else {
                    printf("Slot %d: [" DIM "Skip" RESET "]  ", i + 1);
                }
            }
            printf("\n");
        } else if (ui->raw_selected[0]) {
            printf("%s\n", ui->raw_selected);
        } else {
            printf("Slot 1: [ -- ]  Slot 2: [ -- ]  Slot 3: [ -- ]\n");
        }

        printf("\n--------------------------------------------------------------------------------------\n");
        if (ui->locked) {
            printf(" " GREEN "Plan locked! Waiting for round resolution..." RESET "\n");
        } else {
            printf(" [1-5] Pick   [0] Skip   [Bksp] Undo   [Enter] Lock\n");
            printf(" [U + 1-5] Baygon %s(2 AP)%s   [Q] Quit\n",
                   ui->ap >= 2 ? BOLD MAGENTA : DIM, RESET);
        }
        printf("--------------------------------------------------------------------------------------\n");
    }

    if (ui->notice[0]) {
        printf(" %s> %s%s\n", YELLOW, ui->notice, RESET);
    }

    if (ui->last_result_count > 0) {
        printf("\n " DIM "PREVIOUS ROUND SUMMARY:" RESET "\n");
        for (int i = 0; i < ui->last_result_count; i++) {
            printf("  " DIM "%s" RESET "\n", ui->last_result[i]);
        }
    }
    printf(" TIME LEFT: ");
    print_seconds(ui->time_left);
}

static void parse_slot_result_line(UiState *ui, const char *msg) {
    /* Expected: "Slot 1: P1 Kagat / P2 Sagang | damage taken P1=0 P2=0" */
    const char *p1_start = strstr(msg, "P1 ");
    const char *mid = p1_start ? strstr(p1_start + 3, " / P2 ") : NULL;
    const char *dmg_part = mid ? strstr(mid + 6, " | damage taken ") : NULL;
    int d1 = 0, d2 = 0;

    if (!p1_start || !mid || !dmg_part || ui->result_slot_count >= 3) return;
    if (sscanf(dmg_part + 16, "P1=%d P2=%d", &d1, &d2) != 2) return;

    SlotResult *sr = &ui->result_slots[ui->result_slot_count++];
    int len1 = (int)(mid - (p1_start + 3));
    int len2 = (int)(dmg_part - (mid + 6));
    if (len1 < 0) len1 = 0;
    if (len1 > 31) len1 = 31;
    if (len2 < 0) len2 = 0;
    if (len2 > 31) len2 = 31;

    memcpy(sr->p1_card, p1_start + 3, (size_t)len1);
    sr->p1_card[len1] = '\0';
    memcpy(sr->p2_card, mid + 6, (size_t)len2);
    sr->p2_card[len2] = '\0';
    sr->p1_dmg = d1;
    sr->p2_dmg = d2;
}

static void handle_info_line(UiState *ui, const char *msg) {
    int r, p1, p2, ap, en, sec, slot_num, cost;
    int s1, s2, s3, e_used, e_max;
    int b1, a1, b2, a2;

    // 1. "Round 1 | HP P1=50 P2=50 | Your AP=0/2 | Energy=5"
    if (sscanf(msg, "Round %d | HP P1=%d P2=%d | Your AP=%d/2 | Energy=%d",
               &r, &p1, &p2, &ap, &en) == 5) {
        ui->round = r;
        ui->p1_hp = p1;
        ui->p2_hp = p2;
        ui->ap = ap;
        ui->energy_max = en;
        ui->energy_used = 0;
        ui->hand_count = 0;
        ui->has_slots = 0;
        ui->raw_selected[0] = '\0';
        ui->in_result = 0;
        ui->notice[0] = '\0';
    }
    // 2. "[1] Sagang                cost 1"
    else if (msg[0] == '[' && msg[1] >= '1' && msg[1] <= '5' && msg[2] == ']') {
        const char *cost_ptr = strstr(msg, "cost ");
        slot_num = msg[1] - '0';
        if (cost_ptr && sscanf(cost_ptr, "cost %d", &cost) == 1) {
            int idx = slot_num - 1;
            const char *name_start = msg + 4;
            int len = (int)(cost_ptr - name_start);
            while (len > 0 && name_start[len - 1] == ' ') len--;
            if (len > 31) len = 31;
            memcpy(ui->cards[idx], name_start, (size_t)len);
            ui->cards[idx][len] = '\0';
            ui->costs[idx] = cost;
            ui->converted[idx] = (strstr(msg, "(converted)") != NULL);
            if (slot_num > ui->hand_count) ui->hand_count = slot_num;
        }
    }
    // 3. "Selected: 1 2 4 | Energy 3/5"
    else if (!strncmp(msg, "Selected:", 9)) {
        if (sscanf(msg, "Selected: %d %d %d | Energy %d/%d",
                   &s1, &s2, &s3, &e_used, &e_max) == 5) {
            ui->slots[0] = s1;
            ui->slots[1] = s2;
            ui->slots[2] = s3;
            ui->energy_used = e_used;
            ui->energy_max = e_max;
            ui->has_slots = 1;
        } else {
            ui->has_slots = 0;
            snprintf(ui->raw_selected, sizeof(ui->raw_selected), "%.*s",
                     (int)sizeof(ui->raw_selected) - 1, msg);
        }
        if (strstr(msg, "Convert which position?")) {
            snprintf(ui->notice, sizeof(ui->notice),
                     "CONVERT MODE: Press [1-5] to convert card, or [U] to cancel");
        } else {
            ui->notice[0] = '\0';
        }
    }
    // 4. "25 seconds remaining."
    else if (sscanf(msg, "%d seconds remaining.", &sec) == 1) {
        ui->time_left = sec;
        printf("\b\b\b");
        print_seconds(sec);
        return;
    }
    // 5. "Round 1 result"
    else if (sscanf(msg, "Round %d result", &r) == 1) {
        ui->round = r;
        ui->in_result = 1;
        ui->result_slot_count = 0;
        ui->result_done = 0;
        ui->res_hp_before[0] = ui->p1_hp;
        ui->res_hp_before[1] = ui->p2_hp;
        ui->last_result_count = 0;
        ui->notice[0] = '\0';
    }
    // 6. Result lines ("Slot 1: ...", "HP: ...", "AP: ...")
    else if (ui->in_result && !strncmp(msg, "Slot ", 5)) {
        int previous_count = ui->result_slot_count;
        parse_slot_result_line(ui, msg);
        if (ui->result_slot_count == previous_count) return;
        animate_slot(ui, draw_ui);
        if (ui->last_result_count < 6) {
            snprintf(ui->last_result[ui->last_result_count++], sizeof(ui->last_result[0]),
                     "%.*s", (int)sizeof(ui->last_result[0]) - 1, msg);
        }
        return;
    }
    else if (ui->in_result && sscanf(msg, "HP: P1 %d -> %d | P2 %d -> %d", &b1, &a1, &b2, &a2) == 4) {
        ui->res_hp_before[0] = b1;
        ui->res_hp_after[0]  = a1;
        ui->res_hp_before[1] = b2;
        ui->res_hp_after[1]  = a2;
        ui->p1_hp = a1;
        ui->p2_hp = a2;
        if (ui->last_result_count < 6) {
            snprintf(ui->last_result[ui->last_result_count++], sizeof(ui->last_result[0]),
                     "%.*s", (int)sizeof(ui->last_result[0]) - 1, msg);
        }
    }
    else if (ui->in_result && sscanf(msg, "AP: P1 %d -> %d | P2 %d -> %d", &b1, &a1, &b2, &a2) == 4) {
        ui->result_done = 1;
        ui->res_ap_before[0] = b1;
        ui->res_ap_after[0]  = a1;
        ui->res_ap_before[1] = b2;
        ui->res_ap_after[1]  = a2;
        ui->ap = a2;
        if (ui->last_result_count < 6) {
            snprintf(ui->last_result[ui->last_result_count++], sizeof(ui->last_result[0]),
                     "%.*s", (int)sizeof(ui->last_result[0]) - 1, msg);
        }
    }
    // 7. Suppress the long wrapping controls sentence (already drawn in our box)
    else if (!strncmp(msg, "Choose hand", 11)) {
        return;
    }
    // 8. End-of-game winner / draw banner
    else if (strstr(msg, "wins!") || strstr(msg, "draw.")) {
        ui->game_over = 1;
        snprintf(ui->ending, sizeof(ui->ending), "%.*s",
                 (int)sizeof(ui->ending) - 1, msg);
    }
    // 9. Any other status/error notice from the server
    else {
        snprintf(ui->notice, sizeof(ui->notice), "%.*s",
                 (int)sizeof(ui->notice) - 1, msg);
    }

    draw_ui(ui);
}

/* Client sends keys with a round ID. Only the server accepts a draft or spends AP. */
int main(int argc, char *argv[]) {
    Socket peer;
    Line remote = {{0}, 0, 0};
    UiState ui = {0};
    int can_type = 0, greeted = 0, status = 1, round = 0;

    ui.p1_hp = 50;
    ui.p2_hp = 50;
    ui.energy_max = 5;

    if (argc != 3 || !valid_port(argv[2])) {
        fprintf(stderr, "Usage: %s server_ip port\n", argv[0]);
        return 1;
    }
    if (net_start() != 0) return 1;
    peer = net_connect(argv[1], argv[2]);
    if (peer == NO_SOCKET) {
        puts("Could not connect. Check server IP, port and network.");
        net_stop();
        return 1;
    }
    if (keyboard_start() < 0) goto cleanup;

    snprintf(ui.notice, sizeof(ui.notice),
             "Connected! Choices are registered and displayed as you type.");
    draw_ui(&ui);

    for (;;) {
        int events = net_wait(peer, 1);
        if (events < 0) break;
        if (events & PEER_READY) {
            char ch;
            int complete;
            if (net_byte(peer, &ch) <= 0) { puts("\nServer disconnected."); break; }
            complete = line_add(&remote, ch);
            if (complete < 0) break;
            if (complete > 0) {
                int values[3];
                if (!greeted) {
                    if (strcmp(remote.text, "IPIS-DEMO 2")) {
                        puts("Incompatible protocol; rebuild both programs.");
                        break;
                    }
                    greeted = 1;
                } else if (!strncmp(remote.text, "INFO ", 5)) {
                    handle_info_line(&ui, remote.text + 5);
                } else if (!strncmp(remote.text, "TURN ", 5) &&
                           parse_numbers(remote.text + 5, values, 3)) {
                    if (values[0] < 1 ||
                        values[1] < 1 || values[1] > 2 ||
                        values[2] != TURN_SECONDS) break;
                    round = values[0];
                    keyboard_clear();
                    can_type = values[1] == 2;

                    ui.round = round;
                    ui.active_player = values[1];
                    ui.time_left = values[2];
                    ui.can_type = can_type;
                    ui.locked = 0;
                    ui.in_result = 0;
                    ui.notice[0] = '\0';
                    draw_ui(&ui);
                } else if (!strncmp(remote.text, "LOCKED ", 7) &&
                           parse_numbers(remote.text + 7, values, 2)) {
                    if (values[0] != round || values[1] < 1 || values[1] > 2) break;
                    can_type = 0;
                    ui.can_type = 0;
                    ui.locked = 1;
                    draw_ui(&ui);
                } else if (!strcmp(remote.text, "DONE")) {
                    status = 0;
                    break;
                } else if (!strcmp(remote.text, "ABORT")) break;
                else { puts("Unknown server message."); break; }
            }
        }
        if (events & KEYBOARD_READY) {
            char ch, message[80];
            if (keyboard_byte(&ch) <= 0) break;
            if (ch == 'q' || ch == 'Q' || ch == 3) break;
            if (can_type) {
                snprintf(message, sizeof(message), "KEY %d %d\n", round, (unsigned char)ch);
                if (net_send(peer, message) < 0) break;
                if (ch == '\n' || ch == '\r') can_type = 0;
            }
        }
    }
    if (status != 0) net_send(peer, "QUIT\n");
cleanup:
    keyboard_stop();
    net_close(peer);
    net_stop();
    return status;
}
