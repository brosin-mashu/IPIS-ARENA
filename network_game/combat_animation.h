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

/* Shared by the host and client after decoding the same slot result. */
static void draw_result_box(const UiState *ui) {
    const SlotResult *current = ui->result_slot_count
        ? &ui->result_slots[ui->result_slot_count - 1] : NULL;
    const char *moves[2] = {current ? current->p1_card : "Idle",
                           current ? current->p2_card : "Idle"};
    const char *const *art[2];
    const char *colors[2];
    int damage[2] = {0, 0};
    int advance[2] = {0, 0};
    int revealed = ui->result_slot_count - ui->winding_up;

    for (int i = 0; i < revealed; i++) {
        damage[0] += ui->result_slots[i].p1_dmg;
        damage[1] += ui->result_slots[i].p2_dmg;
    }

    printf("+==========================================================================+\n");
    printf(" ROUND %d RESULTS\n", ui->round);
    for (int p = 0; p < 2; p++) {
        int ko = ui->result_done && ui->res_hp_after[p] <= 0;
        int hit = current && (p ? current->p2_dmg : current->p1_dmg);
        colors[p] = ko || (!ui->result_done && !ui->winding_up && hit)
            ? RED : card_color(moves[p]);
        art[p] = card_sprite(ui->winding_up && strcmp(moves[p], "Baygon") != 0
                             ? NULL : moves[p], p, ko);
        if (!ui->winding_up && !ko && current) {
            int opponent_hit = p ? current->p1_dmg : current->p2_dmg;
            advance[p] = opponent_hit ? 2 : hit ? -2 : 0;
        }
        if (ko) moves[p] = "KO!";
    }
    printf("       P1 [%s%-20.20s%s]         P2 [%s%-20.20s%s]\n",
           colors[0], moves[0], RESET, colors[1], moves[1], RESET);
    for (int row = 0; row < 4; row++) {
        printf("%*s%s%-19s%s%*s%-5s%*s%s%-19s%s\033[K\n",
               10 + advance[0], "", colors[0], art[0][row], RESET,
               5 - advance[0], "", row == 1 ? "VS" : "",
               4 - advance[1], "", colors[1], art[1][row], RESET);
    }

    printf("\033[K");
    if (ui->result_done) {
        print_stat_footer_row("P1", ui->res_hp_before[0], ui->res_hp_after[0],
                              ui->res_ap_before[0], ui->res_ap_after[0]);
        print_stat_footer_row("P2", ui->res_hp_before[1], ui->res_hp_after[1],
                              ui->res_ap_before[1], ui->res_ap_after[1]);
    } else {
        for (int p = 0; p < 2; p++) {
            int hp = ui->res_hp_before[p] - damage[p];
            int hit = current ? (p ? current->p2_dmg : current->p1_dmg) : 0;
            printf(" P%d HP %s%2d%s/50", p + 1,
                   hit && !ui->winding_up ? RED : RESET, hp > 0 ? hp : 0, RESET);
            if (hit && !ui->winding_up) printf(RED "  -%d HP" RESET, hit);
            puts("\033[K");
        }
    }
    puts("+--------------------------------------------------------------------------+");
    for (int i = 0; i < SLOTS; i++) {
        if (i < revealed) {
            const SlotResult *slot = &ui->result_slots[i];
            char outcome[32];
            const char *color = RESET;
            format_slot_outcome(slot, outcome, sizeof(outcome), &color);
            printf(" Slot %d  %-20.20s  %-20.20s  %s%s%s\033[K\n",
                   i + 1, slot->p1_card, slot->p2_card, color, outcome, RESET);
        } else {
            printf(" Slot %d  %s\033[K\n", i + 1,
                   i < ui->result_slot_count ? "Revealing..." : "Pending");
        }
    }
    puts("+==========================================================================+");
}

static void animate_slot(UiState *ui, void (*draw)(const UiState *)) {
    ui->winding_up = 1;
    draw(ui);
    sleep_ms(200);
    ui->winding_up = 0;
    draw(ui);
}
