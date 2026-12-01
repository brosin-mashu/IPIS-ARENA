#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "net.h"
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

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
    int converting;

    int p1_hp, p2_hp;
    int ap;
    int energy_used, energy_max;

    char cards[5][32];
    int costs[5];
    int converted[5];
    int hand_count;

    int slots[3];
    int has_slots;

    int in_result;
    int result_done;
    SlotResult result_slots[3];
    int result_slot_count;
    int res_hp_before[2], res_hp_after[2];
    int res_ap_before[2], res_ap_after[2];

    char last_result[6][80];
    int last_result_count;

    int game_over;
    char ending[96];
    char notice[96];
} UiState;

static void sleep_ms(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

static const char *card_color(const char *name) {
    if (strstr(name, "Ulti") || strstr(name, "ulti"))     return MAGENTA;
    if (strstr(name, "Layog") || strstr(name, "layog"))   return YELLOW;
    if (strstr(name, "Kagat") || strstr(name, "kagat"))   return RED;
    if (strstr(name, "Sagang") || strstr(name, "sagang")) return CYAN;
    if (strstr(name, "Dulag") || strstr(name, "dulag"))   return GREEN;
    return RESET;
}

static const char *card_desc(const char *name) {
    if (strstr(name, "Ulti") || strstr(name, "ulti"))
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
        if (strstr(name, "Ulti") || strstr(name, "ulti"))     return is_p2 ? ULTI_P2   : ULTI_P1;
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
    int p1_ulti   = (strstr(sr->p1_card, "Ulti")   || strstr(sr->p1_card, "ulti"));
    int p2_ulti   = (strstr(sr->p2_card, "Ulti")   || strstr(sr->p2_card, "ulti"));
    int p1_layog  = (strstr(sr->p1_card, "Layog")  || strstr(sr->p1_card, "layog"));
    int p2_layog  = (strstr(sr->p2_card, "Layog")  || strstr(sr->p2_card, "layog"));

    if (sr->p1_dmg == 0 && sr->p2_dmg == 0) {
        if ((p1_sagang && !p2_sagang) || (p2_sagang && !p1_sagang)) {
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
            snprintf(out, out_sz, "Counter! P1 -%d HP", sr->p1_dmg);
        else if (p2_ulti && (p1_sagang || p1_dulag))
            snprintf(out, out_sz, "Pierced! P1 -%d HP", sr->p1_dmg);
        else
            snprintf(out, out_sz, "Hit! P1 -%d HP", sr->p1_dmg);
        *color = RED;
    } else {
        if (p1_dulag && p2_layog)
            snprintf(out, out_sz, "Counter! P2 -%d HP", sr->p2_dmg);
        else if (p1_ulti && (p2_sagang || p2_dulag))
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
        printf("| %-24s | AP: %d -> %d  " BOLD MAGENTA "[ULTI READY!]" RESET "                               |\n",
               hp_str, ap_before, ap_after);
    } else {
        printf("| %-24s | AP: %d -> %d                                              |\n",
               hp_str, ap_before, ap_after);
    }
}

static void draw_result_box(const UiState *ui) {
    const char *p1_move = "Idle";
    const char *p2_move = "Idle";
    if (ui->result_slot_count > 0) {
        const SlotResult *cur = &ui->result_slots[ui->result_slot_count - 1];
        if (cur->p1_card[0] && strcmp(cur->p1_card, "Skip") != 0 && strcmp(cur->p1_card, "Pass") != 0)
            p1_move = cur->p1_card;
        if (cur->p2_card[0] && strcmp(cur->p2_card, "Skip") != 0 && strcmp(cur->p2_card, "Pass") != 0)
            p2_move = cur->p2_card;
    }

    int p1_ko = (ui->result_done && ui->res_hp_after[0] <= 0);
    int p2_ko = (ui->result_done && ui->res_hp_after[1] <= 0);
    const char *p1_label = p1_ko ? "KO!" : p1_move;
    const char *p2_label = p2_ko ? "KO!" : p2_move;
    const char *p1_c = p1_ko ? RED : (strcmp(p1_move, "Idle") == 0 ? DIM : card_color(p1_move));
    const char *p2_c = p2_ko ? RED : (strcmp(p2_move, "Idle") == 0 ? DIM : card_color(p2_move));
    const char *const *p1_art = card_sprite(p1_move, 0, p1_ko);
    const char *const *p2_art = card_sprite(p2_move, 1, p2_ko);

    printf("+====================================================================================+\n");
    printf("| ROUND %-2d RESULTS                                                                   |\n", ui->round);
    printf("+------------------------------------------------------------------------------------+\n");
    printf("|            P1 [%s%-17.17s%s]                P2 [%s%-17.17s%s]            |\n",
           p1_c, p1_label, RESET, p2_c, p2_label, RESET);
    for (int row = 0; row < 4; row++) {
        if (row == 1) {
            printf("|              %s%-17s%s         " BOLD YELLOW "VS" RESET "          %s%-17s%s               |\n",
                   p1_c, p1_art[row], RESET, p2_c, p2_art[row], RESET);
        } else {
            printf("|              %s%-17s%s                     %s%-17s%s               |\n",
                   p1_c, p1_art[row], RESET, p2_c, p2_art[row], RESET);
        }
    }
    printf("+------------------------------------------------------------------------------------+\n");
    for (int i = 0; i < ui->result_slot_count; i++) {
        const SlotResult *sr = &ui->result_slots[i];
        char outcome[32];
        const char *out_c = RESET;
        format_slot_outcome(sr, outcome, sizeof(outcome), &out_c);
        printf("| Slot %d | P1: %s%-17s%s vs  P2: %s%-17s%s  -> %s%-19s%s   |\n",
               i + 1,
               card_color(sr->p1_card), sr->p1_card, RESET,
               card_color(sr->p2_card), sr->p2_card, RESET,
               out_c, outcome, RESET);
    }
    printf("+------------------------------------------------------------------------------------+\n");
    if (ui->result_done) {
        print_stat_footer_row("P1", ui->res_hp_before[0], ui->res_hp_after[0],
                              ui->res_ap_before[0], ui->res_ap_after[0]);
        print_stat_footer_row("P2", ui->res_hp_before[1], ui->res_hp_after[1],
                              ui->res_ap_before[1], ui->res_ap_after[1]);
    } else {
        printf("| " DIM "Resolving slot %d of 3..." RESET "                                                           |\n",
               ui->result_slot_count);
    }
    printf("+====================================================================================+\n");
}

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
    printf(CLR);
    if (ui->in_result) {
        draw_result_box(ui);
        if (ui->game_over) {
            printf("\n " BOLD GREEN "%s" RESET "\n", ui->ending);
            printf("======================================================================================\n");
        }
        if (ui->notice[0]) {
            printf("\n %s> %s%s\n", YELLOW, ui->notice, RESET);
        }
        fflush(stdout);
        return;
    }

    printf("======================================================================================\n");
    if (ui->round == 0) {
        printf(" IPIS ARENA  |  Connected as Player 1 (Server)\n");
        printf("======================================================================================\n");
        if (ui->notice[0]) printf("\n %s\n", ui->notice);
        fflush(stdout);
        return;
    }

    printf(" ROUND %d\n", ui->round);
    printf("--------------------------------------------------------------------------------------\n");
    printf(" P1 (You): ");
    print_hp_bar(ui->p1_hp, 50);
    printf("  |  AP: %s%d/2%s  |  Energy: %s%d/%d%s\n",
           ui->ap >= 2 ? BOLD MAGENTA : RESET, ui->ap, RESET,
           CYAN, ui->energy_max - ui->energy_used, ui->energy_max, RESET);
    printf(" P2 (Opp): ");
    print_hp_bar(ui->p2_hp, 50);
    printf("\n======================================================================================\n\n");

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
        } else {
            printf("Slot 1: [ -- ]  Slot 2: [ -- ]  Slot 3: [ -- ]\n");
        }

        printf("\n--------------------------------------------------------------------------------------\n");
        if (ui->locked) {
            printf(" " GREEN "Plan locked! Waiting for round resolution..." RESET "\n");
        } else if (ui->converting) {
            printf(" " BOLD MAGENTA "CONVERT MODE:" RESET " Press [1-%d] to convert, or [U] to cancel\n",
                   ui->hand_count);
        } else {
            printf(" [1-5] Pick   [0] Skip   [Bksp] Undo   [Enter] Lock\n");
            printf(" [U + 1-5] Ulti %s(2 AP)%s   [Q] Quit\n",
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

static void sync_server_ui(UiState *ui, const Game *game, int active_p,
                           const Planning *p1_draft, int p1_locked,
                           int remaining, const char *notice) {
    const Player *p1 = &game->players[0];
    const Player *p2 = &game->players[1];

    ui->round = game->round;
    ui->active_player = active_p + 1;
    ui->time_left = remaining;
    ui->can_type = (active_p == 0 && !p1_locked);
    ui->locked = p1_locked;
    ui->converting = (active_p == 0 && p1_draft) ? p1_draft->converting : 0;
    ui->in_result = 0;

    ui->p1_hp = p1->hp;
    ui->p2_hp = p2->hp;
    ui->ap = p1->ap;
    ui->energy_max = 5;
    ui->energy_used = 0;

    if (active_p == 0 || p1_locked) {
        ui->hand_count = p1->hand_count;
        for (int i = 0; i < p1->hand_count; i++) {
            snprintf(ui->cards[i], sizeof(ui->cards[i]), "%s", card_name(p1->hand[i]));
            ui->costs[i] = card_cost(p1->hand[i]);
            ui->converted[i] = (p1->original[i] != p1->hand[i]);
        }
        ui->has_slots = 1;
        for (int i = 0; i < SLOTS; i++) {
            int pick = p1_draft ? p1_draft->plan.picks[i] : 0;
            ui->slots[i] = pick;
            if (pick > 0) ui->energy_used += card_cost(p1->hand[pick - 1]);
        }
    } else {
        ui->hand_count = 0;
        ui->has_slots = 0;
    }

    if (notice && notice[0]) {
        snprintf(ui->notice, sizeof(ui->notice), "%.*s", (int)sizeof(ui->notice) - 1, notice);
    } else {
        ui->notice[0] = '\0';
    }
}

/* The server owns hands, AP, drafts and the planning deadline. */
static int player_message(Socket peer, int p, const char *text) {
    if (p == 1) return net_info(peer, text);
    return 0;
}

static int show_hand(Socket peer, const Game *game, int p) {
    char text[200];
    int i;
    const Player *player = &game->players[p];
    if (p == 0) return 0;
    snprintf(text, sizeof(text), "Round %d | HP P1=%d P2=%d | Your AP=%d/2 | Energy=5",
             game->round, game->players[0].hp, game->players[1].hp, player->ap);
    if (player_message(peer, p, text) < 0) return -1;
    for (i = 0; i < player->hand_count; i++) {
        snprintf(text, sizeof(text), "[%d] %-19s cost %d%s", i + 1,
                 card_name(player->hand[i]), card_cost(player->hand[i]),
                 player->original[i] != player->hand[i] ? " (converted)" : "");
        if (player_message(peer, p, text) < 0) return -1;
    }
    return player_message(peer, p, "Choose hand positions 0-5; 0 skips. Backspace edits. U then position converts (2 AP). Enter locks. Q quits.");
}

static int show_draft(Socket peer, int p, const Player *player, const Planning *draft) {
    char text[160];
    int i, cost = 0;
    if (p == 0) return 0;
    for (i = 0; i < SLOTS; i++)
        if (draft->plan.picks[i]) cost += card_cost(player->hand[draft->plan.picks[i] - 1]);
    snprintf(text, sizeof(text), "Selected: %d %d %d | Energy %d/5%s",
             draft->plan.picks[0], draft->plan.picks[1], draft->plan.picks[2], cost,
             draft->converting ? " | Convert which position? (U cancels)" : "");
    return player_message(peer, p, text);
}

/* Receive one player's edits, but continue detecting quit/disconnect from both.
   A frame begun outside P2's turn cannot become valid by finishing later. */
static int take_turn(Socket peer, Game *game, int p, Planning *draft,
                     const Planning *p1_draft, int p1_locked, UiState *ui,
                     Line *remote, int *frame_round, int *frame_allowed) {
    char text[200];
    char notice[96] = "";
    double deadline;
    int last_seconds = TURN_SECONDS;
    keyboard_clear();
    snprintf(text, sizeof(text), "TURN %d %d %d\n", game->round, p + 1, TURN_SECONDS);
    if (net_send(peer, text) < 0) return -1;

    sync_server_ui(ui, game, p, p1_draft, p1_locked, TURN_SECONDS, notice);
    draw_ui(ui);

    if (p == 1) {
        if (show_hand(peer, game, p) < 0 || show_draft(peer, p, &game->players[p], draft) < 0)
            return -1;
    }

    deadline = net_now() + TURN_SECONDS;
    for (;;) {
        int events, key = -1;
        int remaining = (int)(deadline - net_now() + 0.999);
        if (net_now() >= deadline) {
            if (p == 1 && player_message(peer, p, "Time expired. Current valid selections submitted; empty slots pass.") < 0)
                return -1;
            break;
        }
        if (remaining != last_seconds) {
            last_seconds = remaining;
            if (remaining % 5 == 0 || remaining <= 5) {
                ui->time_left = remaining;
                printf("\b\b\b");
                print_seconds(remaining);
                snprintf(text, sizeof(text), "%d seconds remaining.", remaining);
                if (net_info(peer, text) < 0) return -1;
            }
        }
        events = net_wait(peer, 1);
        if (events < 0) return -1;
        /* Deadline wins even if a key/socket became ready on the final poll. */
        if (net_now() >= deadline) continue;
        if (events & PEER_READY) {
            char ch;
            int complete, values[2];
            if (net_byte(peer, &ch) <= 0) return -1;
            if (remote->used == 0 && !remote->invalid) {
                *frame_round = game->round;
                *frame_allowed = p == 1;
            }
            complete = line_add(remote, ch);
            if (complete > 0 && strcmp(remote->text, "QUIT") == 0) return -1;
            if (complete != 0) {
                if (complete < 0 || strncmp(remote->text, "KEY ", 4) != 0 ||
                    !parse_numbers(remote->text + 4, values, 2) || values[1] > 127) {
                    if (net_info(peer, "Invalid input message.") < 0) return -1;
                } else if (p != 1 || !*frame_allowed || *frame_round != game->round ||
                           values[0] != game->round) {
                    if (net_info(peer, "Not your active planning turn, or stale round.") < 0) return -1;
                } else key = values[1];
            }
        }
        if (events & KEYBOARD_READY) {
            char ch;
            if (keyboard_byte(&ch) <= 0) return -1;
            if (ch == 'q' || ch == 'Q' || ch == 3) return -1;
            if (p == 0) key = (unsigned char)ch;
            /* Ignore host typing while the client is planning. */
        }
        if (key >= 0) {
            int result = planning_key(game, p, draft, key, text, sizeof(text));
            if (result == 3) return -1;
            if (result == 1) break;
            if (p == 0) {
                if (result < 0)
                    snprintf(notice, sizeof(notice), "%.*s", (int)sizeof(notice) - 1, text);
                else
                    notice[0] = '\0';
                sync_server_ui(ui, game, p, p1_draft, p1_locked,
                               last_seconds > 0 ? last_seconds : 0, notice);
                draw_ui(ui);
            } else {
                if (result < 0 && player_message(peer, p, text) < 0) return -1;
                if (result == 2 && show_hand(peer, game, p) < 0) return -1;
                if (show_draft(peer, p, &game->players[p], draft) < 0) return -1;
            }
        }
    }
    snprintf(text, sizeof(text), "LOCKED %d %d\n", game->round, p + 1);
    if (net_send(peer, text) < 0) return -1;
    if (p == 0) {
        sync_server_ui(ui, game, p, p1_draft, 1,
                       last_seconds > 0 ? last_seconds : 0, "");
        draw_ui(ui);
    }
    return 0;
}

static int show_report(Socket peer, const Game *game, const RoundReport *r,
                       int round, UiState *ui) {
    char text[200];
    int slot;

    ui->round = round;
    ui->p1_hp = game->players[0].hp;
    ui->p2_hp = game->players[1].hp;
    ui->ap = game->players[0].ap;
    ui->energy_used = 0;
    ui->in_result = 1;
    ui->result_done = 0;
    ui->result_slot_count = 0;
    ui->last_result_count = 0;
    ui->notice[0] = '\0';

    ui->res_hp_before[0] = r->hp_before[0];
    ui->res_hp_before[1] = r->hp_before[1];
    ui->res_hp_after[0]  = game->players[0].hp;
    ui->res_hp_after[1]  = game->players[1].hp;
    ui->res_ap_before[0] = r->ap_before[0];
    ui->res_ap_before[1] = r->ap_before[1];
    ui->res_ap_after[0]  = game->players[0].ap;
    ui->res_ap_after[1]  = game->players[1].ap;

    snprintf(text, sizeof(text), "Round %d result", round);
    if (net_info(peer, text) < 0) return -1;

    for (slot = 0; slot < SLOTS; slot++) {
        const char *c1 = card_name(r->cards[0][slot]);
        const char *c2 = card_name(r->cards[1][slot]);

        if (ui->result_slot_count < 3) {
            SlotResult *sr = &ui->result_slots[ui->result_slot_count++];
            snprintf(sr->p1_card, sizeof(sr->p1_card), "%s", c1);
            snprintf(sr->p2_card, sizeof(sr->p2_card), "%s", c2);
            sr->p1_dmg = r->damage[0][slot];
            sr->p2_dmg = r->damage[1][slot];
        }

        snprintf(text, sizeof(text), "Slot %d: P1 %s / P2 %s | damage taken P1=%d P2=%d",
                 slot + 1, c1, c2, r->damage[0][slot], r->damage[1][slot]);
        if (ui->last_result_count < 6) {
            snprintf(ui->last_result[ui->last_result_count++], sizeof(ui->last_result[0]),
                     "%.*s", (int)sizeof(ui->last_result[0]) - 1, text);
        }
        draw_ui(ui);
        if (net_info(peer, text) < 0) return -1;
        sleep_ms(1500);
    }

    ui->result_done = 1;

    snprintf(text, sizeof(text), "HP: P1 %d -> %d | P2 %d -> %d", r->hp_before[0],
             game->players[0].hp, r->hp_before[1], game->players[1].hp);
    if (ui->last_result_count < 6) {
        snprintf(ui->last_result[ui->last_result_count++], sizeof(ui->last_result[0]),
                 "%.*s", (int)sizeof(ui->last_result[0]) - 1, text);
    }
    if (net_info(peer, text) < 0) return -1;

    snprintf(text, sizeof(text), "AP: P1 %d -> %d | P2 %d -> %d", r->ap_before[0],
             game->players[0].ap, r->ap_before[1], game->players[1].ap);
    if (ui->last_result_count < 6) {
        snprintf(ui->last_result[ui->last_result_count++], sizeof(ui->last_result[0]),
                 "%.*s", (int)sizeof(ui->last_result[0]) - 1, text);
    }
    if (net_info(peer, text) < 0) return -1;

    draw_ui(ui);
    if (game->outcome == ONGOING) {
        sleep_ms(2500);
    }
    return 0;
}

int main(int argc, char *argv[]) {
    Socket listener = NO_SOCKET, peer = NO_SOCKET;
    Game game;
    Line remote = {{0}, 0, 0};
    UiState ui = {0};
    int frame_round = 0, frame_allowed = 0;
    int status = 1;
    char error[128];

    ui.p1_hp = 50;
    ui.p2_hp = 50;
    ui.energy_max = 5;

    if (argc != 2 || !valid_port(argv[1])) {
        fprintf(stderr, "Usage: %s port\n", argv[0]);
        return 1;
    }
    if (net_start() != 0) return 1;
    listener = net_listen(argv[1]);
    if (listener == NO_SOCKET) { puts("Could not listen on that port."); goto cleanup; }

    snprintf(ui.notice, sizeof(ui.notice),
             "Waiting for Player 2 to connect on port %s...", argv[1]);
    draw_ui(&ui);

    peer = net_accept(listener);
    if (peer == NO_SOCKET) goto cleanup;
    net_close(listener);
    listener = NO_SOCKET;
    if (keyboard_start() < 0) goto cancelled;
    if (net_send(peer, "IPIS-DEMO 2\n") < 0) goto cancelled;

    srand((unsigned int)time(NULL));
    game_init(&game);
    while (game.outcome == ONGOING) {
        Planning drafts[2] = {{{{0, 0, 0}}, 0, 0}, {{{0, 0, 0}}, 0, 0}};
        Plan plans[2];
        RoundReport report;
        int turn, round = game.round, first = (round - 1) % 2;
        int p1_locked = 0;
        for (turn = 0; turn < 2; turn++) {
            int p = (first + turn) % 2;
            if (take_turn(peer, &game, p, &drafts[p], &drafts[0], p1_locked,
                          &ui, &remote, &frame_round, &frame_allowed) < 0) goto cancelled;
            plans[p] = drafts[p].plan;
            if (p == 0) p1_locked = 1;
        }
        if (!game_resolve(&game, plans, &report, error, sizeof(error))) goto cancelled;
        if (show_report(peer, &game, &report, round, &ui) < 0) goto cancelled;
    }

    {
        const char *ending = "Both players reached 0 HP: draw.";
        if (game.outcome == PLAYER_ONE_WINS)
            ending = "Player 1 wins!";
        else if (game.outcome == PLAYER_TWO_WINS)
            ending = "Player 2 wins!";

        ui.game_over = 1;
        snprintf(ui.ending, sizeof(ui.ending), "%s", ending);
        draw_ui(&ui);

        if (net_info(peer, ending) < 0 ||
            net_send(peer, "DONE\n") < 0)
            goto cancelled;
    }
    status = 0;
    goto cleanup;
cancelled:
    puts("\nSession cancelled: a player left or a connection failed. No winner awarded.");
    if (peer != NO_SOCKET) net_send(peer, "INFO Session cancelled. No winner awarded.\nABORT\n");
cleanup:
    keyboard_stop();
    if (peer != NO_SOCKET) net_close(peer);
    if (listener != NO_SOCKET) net_close(listener);
    net_stop();
    return status;
}
