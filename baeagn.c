#define _GNU_SOURCE

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef _NOEDIT
#define _NOEDIT (1)
#endif
#define _ALLOW_CASTLE (1)
#define _DEBUG (0)
#define _GAME_LOST (800)
#ifndef _MAXINDEX
#define _MAXINDEX (200)
#endif
#define _MAXLEVEL (48)
#define _MAXLEVEL_GO (32)
#define _MAXLEVEL_EVAL (9)
#define _FRAMESPERSEC (32)
#define _NPS (3 << 20)
#define _SKIPFRAMES (_NPS / _FRAMESPERSEC)
#define _BRDFILE "start.brd"
#define _FENFILE "start.fen"

#define _ALPHA (-20000) // Adjusted as needed
#define _BETA (20000)
#define _OVERDEPTH (2)
#define _S_DEPTH (4)
#define _SORT
#define _PVSEARCH
#define _SVP
#define _CAND7
#undef _CAND250
#define _CANDCUT (200)
#undef _Q0BLK // For opening phase, block Queen's moves at node root

#ifndef _PIECE_CODES
#define _PIECE_CODES (1)
#define _WP (1)
#define _WN (2)
#define _WB (3)
#define _WR (4)
#define _WQ (5)
#define _WK (6)
#define _BP (-1)
#define _BN (-2)
#define _BB (-3)
#define _BR (-4)
#define _BQ (-5)
#define _BK (-6)
#define _WM (7)
#define _BM (-7)
#define _UO (0)
#define _BS (-8)
#endif

typedef signed int s3;
typedef signed int s4;
typedef signed int s5;
typedef signed long long s6;
typedef unsigned int u3;
typedef unsigned int u4;
typedef unsigned int u5;
typedef unsigned long long u6;

typedef u6 NODES;
typedef double TIME;
typedef s3 MOVE[6];
typedef MOVE MOVELIST[_MAXINDEX];
typedef s3 BOARD[9][8];
typedef s4 VALUE;
typedef u4 LEVEL;
typedef u4 MOVEINDEX;

typedef struct {
    int seconds;
    int useconds;
    clock_t clock0;
    clock_t clock1;
    int diffclock;
} ELAPSED;

typedef struct {
    BOARD curr_board;
    BOARD next_board;
    LEVEL bl_len;
    LEVEL depth;
    LEVEL level;
    MOVE best_line[_MAXLEVEL];
    MOVE curr_move;
    MOVEINDEX curr_index;
    MOVEINDEX max_index;
    MOVELIST legal_moves;
    VALUE alpha;
    VALUE best;
    VALUE beta;
    VALUE value;
    VALUE valuelist[_MAXINDEX];
} TREE;

extern ELAPSED elapsed;
extern LEVEL gdepth;
extern LEVEL glevel;
extern TREE *treea;
extern TREE *treeb;
extern MOVE best_move;
extern NODES nodes;
extern int newpv;
extern int pvsready;
extern s4 stm;

extern void init(ELAPSED *elapsed);
extern void update(ELAPSED *elapsed);
extern double dclock(ELAPSED *elapsed);
extern void addm(s5 y, s5 x, s5 y1, s5 x1, MOVEINDEX *curr_index, MOVELIST movelist);
extern void addprom(s5 y, s5 x, s5 y1, s5 x1, s5 to, MOVEINDEX *curr_index, MOVELIST movelist);
extern int analysis(void);
extern VALUE search(TREE *tree_, LEVEL level, LEVEL depth);
extern int board_cmp(BOARD src, BOARD dest);
extern void copy_board(BOARD src, BOARD dest);
extern void copy_move(MOVE src, MOVE dest);
extern void castle(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist);
extern void warn(const char *msg);
extern VALUE eval(BOARD board, LEVEL level);
extern void genP(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist);
extern void genN(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist);
extern void genB(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist);
extern void genR(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist);
extern void genQ(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist);
extern void genK(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist, LEVEL depth);
extern int genFast(BOARD board);
extern MOVEINDEX gendeep(BOARD board, MOVELIST movelist, LEVEL depth);
extern MOVEINDEX gen(BOARD board, MOVELIST movelist, LEVEL level);
extern BOARD *get_init(void);
extern void load(BOARD start);
extern s4 in_check(BOARD board);
extern s4 is_pv(LEVEL level);
extern void makemove(BOARD src, MOVE move, BOARD dest);
extern s4 move_cmp(MOVE src, MOVE dest);
extern void nonslider(BOARD board, s5 y, s5 x, s3 dy, s3 dx, MOVEINDEX *curr_index, MOVELIST movelist);
extern void show_move(MOVE move, BOARD board, u5 stm, char *buf);
extern void slider(BOARD board, s5 y, s5 x, s3 dy, s3 dx, MOVEINDEX *curr_index, MOVELIST movelist);
extern void show_board(BOARD board, FILE *f);
extern void showCI(VALUE value);
extern void transpose(BOARD board);
extern void setup_board(BOARD board);
extern void parse_fen(BOARD board);
extern void parse_pgn(void);
extern void save(BOARD board);

const VALUE _ALPHA_DFL    = (-20000);
const VALUE _BETA_DFL     = (+20000);
const VALUE _MAXVALUE     = (20000);
const VALUE _PAWNUNIT     = (100);
const VALUE _THRESHOLD    = (15000);
VALUE _VALUES[6];

ELAPSED elapsed;
LEVEL gdepth;
LEVEL glevel;
MOVE best_move;
NODES nodes;
TREE *treea;
TREE *treeb;
int newpv;
int pvsready;
s4 stm;

typedef enum {
    NONE,
    ANALYSIS,
    EVAL,
    GO,
} MODES;

MODES gmode = NONE;
s5 exit_code = 0;
static int uci_output = 0;
static int two_candidate_output = 0;
static MOVE root_candidate_moves[2];
static VALUE root_candidate_values[2];
static int root_candidate_count = 0;

static void format_uci_move(MOVE move, BOARD board, int side_to_move,
    char *buf)
{
    int from_rank = side_to_move ? 8 - move[0] : move[0] + 1;
    int to_rank = side_to_move ? 8 - move[2] : move[2] + 1;

    int len = sprintf(buf, "%c%d%c%d",
        'a' + move[1], from_rank, 'a' + move[3], to_rank);
    if (board[move[0]][move[1]] == _WP &&
        move[0] == 6 && move[2] == 7) {
        switch (abs(move[4])) {
        case 2: buf[len++] = 'n'; break;
        case 3: buf[len++] = 'b'; break;
        case 4: buf[len++] = 'r'; break;
        case 5: buf[len++] = 'q'; break;
        default: break;
        }
    }
    buf[len] = '\0';
}

static void show_uci_move(MOVE move, BOARD board, int side_to_move)
{
    char buf[8];
    format_uci_move(move, board, side_to_move, buf);
    printf("BESTMOVE %s\n", buf);
}

static int book_move_from_san(BOARD board, int black_to_move, char *notation,
    MOVE result)
{
    MOVELIST movelist;
    MOVEINDEX move_count;
    MOVEINDEX i;
    int piece = _WP;
    int target_file;
    int target_rank;
    int from_file = -1;
    int from_rank = -1;
    int is_capture = 0;
    int promotion = 0;
    int matches = 0;
    char *p = notation;
    size_t len;

    while (isdigit((unsigned char) *p))
        p++;
    while (*p == '.')
        p++;
    if (!*p || !strcmp(p, "e.p.") || !strcmp(p, "ep"))
        return 0;
    notation = p;

    len = strlen(notation);
    while (len && strchr("+#?!", notation[len - 1]))
        notation[--len] = '\0';
    if (!len)
        return 0;

    if (!strcmp(notation, "O-O") || !strcmp(notation, "0-0") ||
        !strcmp(notation, "O-O-O") || !strcmp(notation, "0-0-0")) {
        int king_side = strlen(notation) == 3;
        move_count = gendeep(board, movelist, 0);
        for (i = 0; i < move_count; i++) {
            MOVE move;
            copy_move(movelist[i], move);
            if (move[0] == 0 && move[1] == 4 && move[2] == 0 &&
                move[3] == (king_side ? 6 : 2)) {
                copy_move(move, result);
                matches++;
            }
        }
        return matches == 1;
    }

    char *equals = strchr(notation, '=');
    if (equals) {
        if (equals[1] == 'N' || equals[1] == 'n')
            promotion = _WN;
        else if (equals[1] == 'B' || equals[1] == 'b')
            promotion = _WB;
        else if (equals[1] == 'R' || equals[1] == 'r')
            promotion = _WR;
        else if (equals[1] == 'Q' || equals[1] == 'q')
            promotion = _WQ;
        else
            return 0;
        if (equals[2])
            return 0;
        *equals = '\0';
        len = (size_t)(equals - notation);
    }
    if (len < 2)
        return 0;

    char *destination = notation + len - 2;
    if (destination[0] < 'a' || destination[0] > 'h' ||
        destination[1] < '1' || destination[1] > '8')
        return 0;
    target_file = destination[0] - 'a';
    target_rank = black_to_move ? '8' - destination[1] :
        destination[1] - '1';
    *destination = '\0';

    if (*notation == 'N' || *notation == 'B' || *notation == 'R' ||
        *notation == 'Q' || *notation == 'K') {
        switch (*notation++) {
        case 'N': piece = _WN; break;
        case 'B': piece = _WB; break;
        case 'R': piece = _WR; break;
        case 'Q': piece = _WQ; break;
        case 'K': piece = _WK; break;
        }
    }
    for (p = notation; *p; p++) {
        if (*p == 'x') {
            if (is_capture)
                return 0;
            is_capture = 1;
        } else if (*p >= 'a' && *p <= 'h') {
            if (from_file >= 0)
                return 0;
            from_file = *p - 'a';
        } else if (*p >= '1' && *p <= '8') {
            if (from_rank >= 0)
                return 0;
            from_rank = black_to_move ? '8' - *p : *p - '1';
        } else {
            return 0;
        }
    }

    move_count = gendeep(board, movelist, 0);
    for (i = 0; i < move_count; i++) {
        MOVE move;
        int captured;
        copy_move(movelist[i], move);
        if (board[move[0]][move[1]] != piece ||
            move[2] != target_rank || move[3] != target_file ||
            (from_file >= 0 && move[1] != from_file) ||
            (from_rank >= 0 && move[0] != from_rank))
            continue;
        captured = board[move[2]][move[3]] < 0 ||
            (piece == _WP && move[1] != move[3]);
        if (captured != is_capture ||
            (promotion && abs(move[4]) != promotion))
            continue;
        copy_move(move, result);
        matches++;
    }
    return matches == 1;
}

static int book_same_position(BOARD first, BOARD second)
{
    int y;
    int x;
    for (y = 0; y < 8; y++)
    for (x = 0; x < 8; x++)
        if (first[y][x] != second[y][x])
            return 0;
    return 1;
}

static int book_select_move(BOARD position, MOVE selected)
{
    const char *filename = stm ? "bookb.bob" : "bookw.bob";
    FILE *file = fopen(filename, "r");
    char *line = NULL;
    size_t line_capacity = 0;
    ssize_t line_length;
    int found = 0;

    if (!file)
        return 0;
    while (!found && (line_length = getline(&line, &line_capacity, file)) >= 0) {
        char *first;
        char *second;
        char *begin = line;
        char *path_token;
        char *path_state;
        char *saveptr;
        BOARD path_board;
        int path_side = 0;
        MOVE book_moves[_MAXINDEX];
        int weights[_MAXINDEX];
        MOVEINDEX count = 0;
        int weight_sum = 0;
        int valid = 1;

        (void) line_length;
        while (isspace((unsigned char)*begin))
            begin++;
        if (*begin == '#' || !*begin)
            continue;
        first = strstr(begin, "//");
        if (!first)
            continue;
        second = strstr(first + 2, "//");
        if (!second)
            continue;
        *first = '\0';
        *second = '\0';

        copy_board(*get_init(), path_board);
        path_board[8][4] = -1;
        path_state = begin;
        for (path_token = strtok_r(path_state, " \t\r\n", &saveptr);
             path_token; path_token = strtok_r(NULL, " \t\r\n", &saveptr)) {
            MOVE move;
            char *san = path_token;
            while (isdigit((unsigned char)*san))
                san++;
            while (*san == '.')
                san++;
            if (!*san)
                continue;
            if (!book_move_from_san(path_board, path_side, path_token, move)) {
                valid = 0;
                break;
            }
            BOARD next_board;
            makemove(path_board, move, next_board);
            copy_board(next_board, path_board);
            path_side = 1 - path_side;
        }
        if (!valid || path_side != stm ||
            !book_same_position(path_board, position))
            continue;

        saveptr = NULL;
        for (char *entry = strtok_r(first + 2, " \t\r\n", &saveptr);
             entry; entry = strtok_r(NULL, " \t\r\n", &saveptr)) {
            char *open = strchr(entry, '(');
            char *close = open ? strchr(open + 1, ')') : NULL;
            int weight = 0;
            MOVE move;
            if (!open || !close || close[1] || close - open != 5 ||
                count >= _MAXINDEX) {
                valid = 0;
                break;
            }
            for (char *digit = open + 1; digit < close; digit++) {
                if (!isdigit((unsigned char)*digit)) {
                    valid = 0;
                    break;
                }
                weight = weight * 10 + (*digit - '0');
            }
            if (!valid)
                break;
            *open = '\0';
            if (!book_move_from_san(position, stm, entry, move)) {
                valid = 0;
                break;
            }
            weights[count] = weight ? weight : 10000;
            weight_sum += weights[count];
            copy_move(move, book_moves[count]);
            count++;
        }
        if (!valid || !count || weight_sum != 10000)
            continue;

        int choice = rand() % 10000;
        int cumulative = 0;
        for (MOVEINDEX i = 0; i < count; i++) {
            cumulative += weights[i];
            if (choice < cumulative) {
                copy_move(book_moves[i], selected);
                found = 1;
                break;
            }
        }
    }
    free(line);
    fclose(file);
    return found;
}

int analysis(void)
{
    BOARD aux;
    BOARD aux2;
    BOARD start;
    char buf[80];
    LEVEL depth;
    LEVEL i;
    TREE *tree;
    s4 ix = 0;
#if _NOEDIT == 3
    parse_pgn();
    exit(0);
#elif _NOEDIT == 2
    parse_fen(start);
    save(start);
#elif _NOEDIT == 1
    parse_pgn();
    load(start);
#else
    load(start);
//    setup_board(start);
//    copy_board(*get_init(), start);
//    save(start);
#endif
    if (gmode == GO && !two_candidate_output &&
        book_select_move(start, best_move)) {
        if (uci_output) {
            show_uci_move(best_move, start, stm % 2);
            puts("BESTSCORE 0");
        } else {
            show_move(best_move, start, stm % 2, buf);
            puts(buf);
        }
        fflush(stdout);
        return 0;
    }
    if (gmode == ANALYSIS)
        show_board(start, stdout);
    static TREE treea_static[_MAXLEVEL];
    static TREE treeb_static[_MAXLEVEL];
    
    treea = treea_static;
    treeb = treeb_static;
    init(&elapsed);
    nodes = 0LL;
    pvsready = 0;
    s5 maxlevel = _MAXLEVEL;
    if (gmode == GO)
	    maxlevel = _MAXLEVEL_GO;
    if (gmode == EVAL)
	    maxlevel = _MAXLEVEL_EVAL;
    for (depth = _S_DEPTH + 1; depth < maxlevel; depth++) {
        tree = &treea[0];
        copy_board(start, tree->curr_board);
        tree->level = 0;
        tree->depth = depth + _OVERDEPTH;
        gdepth = tree->depth;
        tree->alpha = _ALPHA;
        tree->beta = _BETA;
        newpv = 0;
        tree->best = search(treea, 0, 1);
        pvsready = 1;
        update(&elapsed);
        double delapsed = dclock(&elapsed);
        copy_board(start, aux);
	if (gmode == ANALYSIS) {
		fprintf(stdout, "Depth: %u\n", depth);
		fprintf(stdout, "Evaluation: %.2lf\n", 0.01 * (double) tree->best);
		fprintf(stdout, "Branching factor: %.2lf\n", pow((double) nodes, (double) 1 / (depth)));
		fprintf(stdout, "Best variation: ");
		for (i = 0; i < tree->bl_len; i++) {
		    show_move(tree->best_line[i], aux, (i + stm) % 2, buf);
		    makemove(aux, tree->best_line[i], aux2);
		    copy_board(aux2, aux);
		    fprintf(stdout, "%s ", buf);
		}
		fprintf(stdout, "\n");
		if (tree->bl_len & 1)
		    transpose(aux);
		fprintf(stdout, "Elapsed: %.2lf\n", delapsed);
		fprintf(stdout, "NPS: %u\n", (unsigned int) ((double) nodes / delapsed));
		fprintf(stdout, "\n");
		fflush(stdout);
	} else if (gmode == GO) {
		fprintf(stdout, "Depth: %u\n", depth);
		fprintf(stdout, "Evaluation: %.2lf\n", 0.01 * (double) tree->best);
		show_move(best_move, start, stm % 2, buf);
		s5 best = tree->best;
		if (best <= -19994) {
		    sprintf(buf, "RESIGN");
		}
		printf("%s\n", buf);
		fprintf(stdout, "NPS: %u\n", (unsigned int) ((double) nodes / delapsed));
		fprintf(stdout, "\n");
		fflush(stdout);
	}
	copy_move(tree->best_line[0], best_move);
	if (uci_output && gmode == GO) {
	    if (tree->bl_len > 0)
	        show_uci_move(best_move, start, stm % 2);
	    else
	        puts("BESTMOVE none");
	    printf("BESTSCORE %d\n", (int) tree->best);
	    fflush(stdout);
	}
	if (two_candidate_output && root_candidate_count > 0) {
	    for (i = 0; i < root_candidate_count; i++) {
	        char candidate_uci[8];
	        format_uci_move(root_candidate_moves[i], start, stm % 2,
	            candidate_uci);
	        printf("ROOT_CANDIDATE %u %s %d\n", i + 1,
	            candidate_uci, (int) root_candidate_values[i]);
	    }
	    fflush(stdout);
	}
    }
    if (gmode == ANALYSIS) {
        exit_code = 0;
    } else if (gmode == GO) {
        show_move(best_move, start, stm % 2, buf);
	printf("%s\n", buf);
	exit_code = 0;
    } else if (gmode == EVAL) {
        s5 best = tree->best;
	exit_code = best;
    }
    return exit_code;
}

VALUE search(TREE *tree_, LEVEL level, LEVEL depth)
// level means distance from root
// depth means 1 if treea, 0 if treeb
{
    BOARD aux;
    BOARD aux2;
    char buf[80];
    LEVEL bl_lev;
    LEVEL i;
    TREE *tree;
    TREE *ntree;
    VALUE value;
    tree = &tree_[level];
    if (two_candidate_output && tree_ == treea && level == 0)
        root_candidate_count = 0;
    value = eval(tree->curr_board, level);
    if (newpv)
	tree->bl_len = 0;
    if (value < -_THRESHOLD) {
        return (value);
    }
    if (tree->depth == 0) {
        return (value);
    }
    if (tree->depth <= _OVERDEPTH)
    if (value > -(_PAWNUNIT >> 1)) {
        return (value);
    }
    if (depth)
        glevel = level;
    tree->max_index = gen(tree->curr_board, tree->legal_moves, depth);
    if (tree->max_index == 0) {
        return (-_MAXVALUE + level);
    }
    if (newpv)
	tree->bl_len = 1;
    tree->best = -_MAXVALUE;
    TREE *ntree_base = &tree_[level + 1];
    for (tree->curr_index = 0; tree->curr_index < tree->max_index; (tree->curr_index)++) {
        ntree = ntree_base;
        copy_move(tree->legal_moves[tree->curr_index], tree->curr_move);
        makemove(tree->curr_board, tree->curr_move, tree->next_board);
        copy_board(tree->next_board, ntree->curr_board);
#ifdef _SVP
        if (depth && !two_candidate_output)
        if (level < 1)
        if (tree->curr_index) {
            ntree->level = tree->level + 1;
            ntree->depth = tree->depth - 1;
            ntree->alpha = -(tree->alpha) - 1;
            ntree->beta = -(tree->alpha);
            tree->value = -search(tree_, level + 1, depth);
            if (tree->value <= tree->alpha)
                continue;
        }
#endif
        ntree->level = tree->level + 1;
        ntree->depth = tree->depth - 1;
        if (two_candidate_output && tree_ == treea && level == 0) {
            ntree->alpha = -_MAXVALUE;
            ntree->beta = _MAXVALUE;
        } else {
            ntree->alpha = -(tree->beta);
            ntree->beta = -(tree->alpha);
        }
        tree->value = -search(tree_, level + 1, depth);
        if (two_candidate_output && tree_ == treea && level == 0) {
            if (root_candidate_count == 0 ||
                tree->value > root_candidate_values[0]) {
                if (root_candidate_count > 0) {
                    root_candidate_values[1] = root_candidate_values[0];
                    copy_move(root_candidate_moves[0],
                        root_candidate_moves[1]);
                }
                root_candidate_values[0] = tree->value;
                copy_move(tree->curr_move, root_candidate_moves[0]);
                if (root_candidate_count < 2)
                    root_candidate_count++;
            } else if (root_candidate_count < 2 ||
                tree->value > root_candidate_values[1]) {
                root_candidate_values[1] = tree->value;
                copy_move(tree->curr_move, root_candidate_moves[1]);
                if (root_candidate_count < 2)
                    root_candidate_count++;
            }
        }
        if (!newpv)
            ntree->bl_len = 0;
        newpv = 1;
        if (tree->value > tree->best) {
            tree->best = tree->value;
            tree->bl_len = ntree->bl_len + 1;
            copy_move(tree->curr_move, tree->best_line[0]);
            if (ntree->bl_len > 0)
            for (bl_lev = 0; bl_lev < ntree->bl_len; bl_lev++)
                copy_move(ntree->best_line[bl_lev], \
                    tree->best_line[bl_lev + 1]);
	    if (0) {
            //if (level == 0 && depth == 1 && gmode == 4) {
                update(&elapsed);
                double delapsed = dclock(&elapsed);
                copy_board(treea->curr_board, aux);
                fprintf(stdout, "Depth: %u*\n", treea->depth - _OVERDEPTH);
                fprintf(stdout, "Evaluation: ");
showCI(treea->best);
                fprintf(stdout, "\nBranching factor: %.2lf\n", pow((double) nodes, (double) 1 / (treea->depth - _OVERDEPTH)));
                fprintf(stdout, "Best variation: ");
                for (i = 0; i < treea->bl_len; i++) {
                    show_move(treea->best_line[i], aux, (i + stm) % 2, buf);
                    makemove(aux, treea->best_line[i], aux2);
                    copy_board(aux2, aux);
                    fprintf(stdout, "%s ", buf);
                }
                fprintf(stdout, "\n");
                if (treea->bl_len & 1)
                    transpose(aux);
                fprintf(stdout, "Elapsed: %.2lf\n", delapsed);
		fprintf(stdout, "NPS: %u\n", (unsigned int) ((double) nodes / delapsed));
                fprintf(stdout, "\n");
                fflush(stdout);
            }
            if (tree->best > tree->alpha)
                tree->alpha = tree->best;
            if (tree->alpha >= tree->beta)
                return (tree->beta);
        }
    }
    return (tree->best);
}

#define abs(x) ((x > 0) ? (x) : ((-x)))
#define min(x, y) (((x) < (y)) ? (x) : (y))
VALUE eval(BOARD board, LEVEL level)
{
    BOARD aux;
    int ivalue = 0;
    int kings = 0;
    u5 x;
    u5 y;
    VALUE pvalue = 0;
    VALUE value;
    nodes++;
    if ((nodes % _SKIPFRAMES) == 0) {
        update(&elapsed);
        double delapsed = dclock(&elapsed);
/*	if (gmode == GO)
	if (delapsed > 21500.0)
		exit(0);
*/
    }
    for (y = 0; y < 8; y++)
    for (x = 0; x < 8; x++) {
        switch (board[y][x]) {
        case _WP:
            switch (y) {
            case 1:
            case 2:
            case 3:
                ivalue += 100;
                break;
            case 4:
                ivalue += 120;
                break;
            case 5:
                ivalue += 200;
                break;
            case 6:
                ivalue += 400;
            default:;
            }
            break;
        case _WN:
        case _WB:
        case _WR:
        case _WQ:
            ivalue += _VALUES[(u5) board[y][x]];
            break;
        case _BP:
            switch (y) {
            case 6:
            case 5:
            case 4:
                ivalue -= 100;
                break;
            case 3:
                ivalue -= 120;
                break;
            case 2:
                ivalue -= 200;
                break;
            case 1:
                ivalue -= 400;
                break;
            default:;
            }
            break;
        case _BN:
        case _BB:
        case _BR:
        case _BQ:
            ivalue -= _VALUES[(u5) (-board[y][x])];
            break;
        case _WK: kings++; break;
        case _BK: kings--; break;
        default:;
        }
    }
    for (y = 0; y < 8; y++)
    for (x = 0; x < 8; x++) {
        u5 x1 = x;
        u5 y1 = y;
        if (x1 > 3) x1 = 7 - x1;
        if (y1 > 3) y1 = 7 - y1;
        if (board[y][x] < 0)
            pvalue -= (1 + min(x1, y1));
        else if (board[y][x] > 0)
            pvalue += (1 + min(x1, y1));
    }
    if (kings) {
    if (kings > 0)
        return ( _MAXVALUE - level);
    else
        return (-_MAXVALUE + level);
    }
    value = ivalue + pvalue;
#if 1
    if (treea[level].depth == 1) {
        copy_board(board, aux);
        transpose(aux);
        if (in_check(aux))
            return (_MAXVALUE - (level + 1));
    }
    if (treea[level].depth / 2 == 1) {
    if (in_check(board))
        return (-2000 + value + level);
    if (value > treea[level].alpha) {
        value = value * 10;
        if (value > 1500)
            value = 2000 - level;
        return (value);
        }
    }
#if _OPTIMIZE
    if (value <= -50) {
      int maxcap = genFast(board);
      if (maxcap < 6)
        value += _VALUES[maxcap];
    }
#else
    if (value <= -50) {
        MOVELIST lgl_mvs;
        MOVEINDEX count = gen(board, lgl_mvs, 0);
        nodes += count;
        MOVEINDEX i;
        u4 maxcap = 0;
        for (i = 0; i < count; i++) {
        MOVE lgl_mv;
    	  copy_move(lgl_mvs[i], lgl_mv);
    	  u4 take = -board[lgl_mv[2]][lgl_mv[3]];
    	  if (take > maxcap)
    	    maxcap = take;
        }
        if (maxcap < 6)
    	    value += _VALUES[maxcap];
    }
#endif
#endif
    value += ((nodes & 7) - 3);
    if (level > 1)
        return (value + (treea[level - 2].max_index - treea[level - 1].max_index));
    return (value);
}

MOVEINDEX gen(BOARD board, MOVELIST movelist, LEVEL depth)
// depth means 1 if sortable, 0 otherwise
// FIXME
{
    MOVEINDEX max_index = gendeep(board, movelist, 1);
#ifdef _PVSEARCH
    if (pvsready)
    if (depth)
    if (!newpv)
    if (glevel < treea->bl_len) {
        for (LEVEL level = 0; level < glevel; level++)
        if (treea[level].curr_index) {
            printf("Skip level %d\n", level);
            fflush(stdout);
            goto skippvs;
        }
        MOVE move;
        MOVEINDEX curr_index;
        copy_move(treea->best_line[glevel], move);
        for (curr_index = 0; curr_index < max_index; curr_index++)
        if (!move_cmp(move, movelist[curr_index]))
            break;
        copy_move(movelist[0], movelist[curr_index]);
        copy_move(move, movelist[0]);
        return max_index;
    }
skippvs:
#endif
    if (!depth)
        return max_index;
#ifdef _SORT
    if (glevel < gdepth - _S_DEPTH - 1) {
        MOVEINDEX curr_index;
        MOVEINDEX ncurr_index;
        VALUE valuelist[_MAXINDEX];
        for (curr_index = 0; curr_index < max_index; curr_index++) {
            BOARD aux;
            MOVE move;
            copy_move(movelist[curr_index], move);
            makemove(board, move, aux);
            copy_board(aux, treeb[0].curr_board);
            treeb[0].level = 0;
            LEVEL _s_depth = _S_DEPTH;
            treeb[0].depth = _s_depth;
            treeb[0].alpha = _ALPHA_DFL;
            treeb[0].beta = _BETA_DFL;
            valuelist[curr_index] = -search(treeb, 0, 0);
        }
        for (curr_index = 0; curr_index < max_index; curr_index++)
        for (ncurr_index = curr_index + 1; ncurr_index < max_index; ncurr_index++) {
            if (valuelist[ncurr_index] > valuelist[curr_index]) {
            MOVE move;
            VALUE value;
            copy_move(movelist[ncurr_index], move);
            copy_move(movelist[curr_index], movelist[ncurr_index]);
            copy_move(move, movelist[curr_index]);
            value = valuelist[ncurr_index];
            valuelist[ncurr_index] = valuelist[curr_index];
            valuelist[curr_index] = value;
        }
    }
#ifdef _CAND7
    LEVEL newmax_index = max_index;
    if (glevel)
        newmax_index = 6;
    if (max_index > newmax_index)
        max_index = newmax_index;
#endif
#ifdef _CAND250
    if (glevel)
    for (curr_index = 0; curr_index < max_index; curr_index++)
    if (valuelist[curr_index] < valuelist[0] - _CANDCUT) {
        max_index = curr_index;
        break;
    }
#endif
    }
#endif
    return max_index;
}

void addm(s5 y, s5 x, s5 y1, s5 x1, MOVEINDEX *curr_index, MOVELIST movelist)
{
    movelist[*curr_index][0] = y;
    movelist[*curr_index][1] = x;
    movelist[*curr_index][2] = y1;
    movelist[*curr_index][3] = x1;
    (*curr_index)++;
    if (*curr_index >= _MAXINDEX)
        warn("Index too big");
}

void addprom(s5 y, s5 x, s5 y1, s5 x1, s5 to, MOVEINDEX *curr_index, MOVELIST movelist)
{
    movelist[*curr_index][0] = y;
    movelist[*curr_index][1] = x;
    movelist[*curr_index][2] = y1;
    movelist[*curr_index][3] = x1;
    movelist[*curr_index][4] = to;
    (*curr_index)++;
    if (*curr_index >= _MAXINDEX)
        warn("Index too big");
}

void castle(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist)
{
    BOARD aux;
    if (y != 0) return;
    if (x != 4) return;
    if (board[y][x] != _WK)
        return;
    
#if _CHESS960==0
    // Standard chess castling
    if (board[0][0] == _WR)
    if (board[0][1] == 0)
    if (board[0][2] == 0)
    if (board[0][3] == 0)
    if (board[8][0] == 1) {
        copy_board(board, aux);
        aux[0][2] = _WK;
        aux[0][3] = _WK;
        if (! in_check(aux))
            addm(0, 4, 0, 2, curr_index, movelist);
    }
    if (board[0][7] == _WR)
    if (board[0][6] == 0)
    if (board[0][5] == 0)
    if (board[8][1] == 1) {
        copy_board(board, aux);
        aux[0][5] = _WK;
        aux[0][6] = _WK;
        if (! in_check(aux))
            addm(0, 4, 0, 6, curr_index, movelist);
    }
#else
    // Chess960 castling logic
    s5 i, rook_x;
    
    // Queenside castling (left)
    for (rook_x = 0; rook_x < 4; rook_x++) {
        if (board[0][rook_x] == _WR && board[8][0] == 1) {
            // Check if all squares between king and rook are empty
            int empty = 1;
            for (i = rook_x + 1; i < 4; i++) {
                if (board[0][i] != 0) {
                    empty = 0;
                    break;
                }
            }
            if (empty) {
                copy_board(board, aux);
                aux[0][2] = _WK;  // King moves to c1
                aux[0][3] = _WK;  // Rook moves to d1
                if (! in_check(aux))
                    addm(0, 4, 0, 2, curr_index, movelist);
            }
        }
    }
    
    // Kingside castling (right)
    for (rook_x = 5; rook_x < 8; rook_x++) {
        if (board[0][rook_x] == _WR && board[8][1] == 1) {
            // Check if all squares between king and rook are empty
            int empty = 1;
            for (i = 5; i < rook_x; i++) {
                if (board[0][i] != 0) {
                    empty = 0;
                    break;
                }
            }
            if (empty) {
                copy_board(board, aux);
                aux[0][5] = _WK;  // King moves to f1
                aux[0][6] = _WK;  // Rook moves to g1
                if (! in_check(aux))
                    addm(0, 4, 0, 6, curr_index, movelist);
            }
        }
    }
#endif
}

void genP(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist)
{
    if (board[y + 1][x] == 0) {
        if (y != 6)
            addm(y, x, y + 1, x, curr_index, movelist);
        if (y == 6) {
            s5 to;
            for (to = 5; to >= 2; to--)
                addprom(y, x, y + 1, x, to, curr_index, movelist);
        }
        if (y == 1)
        if (board[y + 2][x] == 0)
            addm(y, x, y + 2, x, curr_index, movelist);
    }
    if (x > 0)
    if (board[y + 1][x - 1] < 0) {
        if (y != 6)
            addm(y, x, y + 1, x - 1, curr_index, movelist);
        else {
            s5 to;
            for (to = 5; to >= 2; to--)
                addprom(y, x, y + 1, x - 1, to, curr_index, movelist);
        }
    }
    if (x < 7)
    if (board[y + 1][x + 1] < 0) {
        if (y != 6)
            addm(y, x, y + 1, x + 1, curr_index, movelist);
        else {
            s5 to;
            for (to = 5; to >= 2; to--)
                addprom(y, x, y + 1, x + 1, to, curr_index, movelist);
        }
    }
#if defined(_BAEAGN_ANDROID)
    if (y == 4 && board[8][4] >= 0 && board[8][4] < 8) {
        s5 ep_file = board[8][4];
        if ((x > 0 && ep_file == x - 1) || (x < 7 && ep_file == x + 1))
        if (board[y][ep_file] == _BP && board[y + 1][ep_file] == 0)
            addm(y, x, y + 1, ep_file, curr_index, movelist);
    }
#endif
}

void genN(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist)
{
    nonslider(board, y, x, +2, -1, curr_index, movelist);
    nonslider(board, y, x, +2, +1, curr_index, movelist);
    nonslider(board, y, x, +1, +2, curr_index, movelist);
    nonslider(board, y, x, +1, -2, curr_index, movelist);
    nonslider(board, y, x, -1, +2, curr_index, movelist);
    nonslider(board, y, x, -1, -2, curr_index, movelist);
    nonslider(board, y, x, -2, -1, curr_index, movelist);
    nonslider(board, y, x, -2, +1, curr_index, movelist);
}

void genB(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist)
{
    slider(board, y, x, +1, -1, curr_index, movelist);
    slider(board, y, x, +1, +1, curr_index, movelist);
    slider(board, y, x, -1, +1, curr_index, movelist);
    slider(board, y, x, -1, -1, curr_index, movelist);
}

void genR(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist)
{
    slider(board, y, x, +1,  0, curr_index, movelist);
    slider(board, y, x,  0, -1, curr_index, movelist);
    slider(board, y, x,  0, +1, curr_index, movelist);
    slider(board, y, x, -1,  0, curr_index, movelist);
}

void genQ(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist)
{
    genR(board, y, x, curr_index, movelist);
    genB(board, y, x, curr_index, movelist);
}

void genK(BOARD board, s5 y, s5 x, MOVEINDEX *curr_index, MOVELIST movelist, LEVEL depth)
{
    nonslider(board, y, x, -1, -1, curr_index, movelist);
    nonslider(board, y, x, -1,  0, curr_index, movelist);
    nonslider(board, y, x, -1, +1, curr_index, movelist);
    nonslider(board, y, x,  0, -1, curr_index, movelist);
    nonslider(board, y, x,  0, +1, curr_index, movelist);
    nonslider(board, y, x, +1, -1, curr_index, movelist);
    nonslider(board, y, x, +1,  0, curr_index, movelist);
    nonslider(board, y, x, +1, +1, curr_index, movelist);
#ifdef _ALLOW_CASTLE
    if (depth == 1)
        castle(board, y, x, curr_index, movelist);
#endif
}

inline void scanm(int taken, int *maxcap) {
  if (taken > *maxcap) {
    *maxcap = taken;
  }
}

inline void fastNonslider(BOARD board, s5 y, s5 x, s5 dy, s5 dx, int *maxcap)
{
  if (! (((y + dy) | (x + dx)) & (~7)))
    scanm(-board[y + dy][x + dx], maxcap);
}

inline void fastSlider(BOARD board, s5 y, s5 x, s5 dy, s5 dx, int *maxcap)
{
  int y1 = y + dy;
  int x1 = x + dx;
  while (! ((y1 | x1) & (~7))) {
    int pc = -board[y1][x1];
    if (pc < 0) return;
    if (pc > 0) {
      scanm(pc, maxcap);
      return;
    }
    y1 += dy;
    x1 += dx;
  }
}

void genFastP(BOARD board, s5 y, s5 x, int *maxcap)
{
    fastNonslider(board, y, x, 1, -1, maxcap);
    fastNonslider(board, y, x, 1,  1, maxcap);
}

void genFastN(BOARD board, s5 y, s5 x, int *maxcap)
{
    fastNonslider(board, y, x, -2, -1, maxcap);
    fastNonslider(board, y, x, -2,  1, maxcap);
    fastNonslider(board, y, x, -1, -2, maxcap);
    fastNonslider(board, y, x, -1,  2, maxcap);
    fastNonslider(board, y, x,  1, -2, maxcap);
    fastNonslider(board, y, x,  1,  2, maxcap);
    fastNonslider(board, y, x,  2, -1, maxcap);
    fastNonslider(board, y, x,  2,  1, maxcap);
}

void genFastB(BOARD board, s5 y, s5 x, int *maxcap)
{
    fastSlider(board, y, x, -1, -1, maxcap);
    fastSlider(board, y, x, -1,  1, maxcap);
    fastSlider(board, y, x,  1, -1, maxcap);
    fastSlider(board, y, x,  1,  1, maxcap);
}

void genFastR(BOARD board, s5 y, s5 x, int *maxcap)
{
    fastSlider(board, y, x, -1,  0, maxcap);
    fastSlider(board, y, x,  0, -1, maxcap);
    fastSlider(board, y, x,  0,  1, maxcap);
    fastSlider(board, y, x,  1,  0, maxcap);
}

void genFastK(BOARD board, s5 y, s5 x, int *maxcap)
{
    fastNonslider(board, y, x, -1, -1, maxcap);
    fastNonslider(board, y, x, -1,  0, maxcap);
    fastNonslider(board, y, x, -1,  1, maxcap);
    fastNonslider(board, y, x,  0, -1, maxcap);
    fastNonslider(board, y, x,  0,  1, maxcap);
    fastNonslider(board, y, x,  1, -1, maxcap);
    fastNonslider(board, y, x,  1,  0, maxcap);
    fastNonslider(board, y, x,  1,  1, maxcap);
}

int genFast(BOARD board)
{
    int maxcap = 0;
    s5 x;
    s5 y;
    for (y = 7; y >= 0; y--)
    for (x = 0; x < 8; x++) {
        switch(board[y][x]) {
        case _WP: genFastP(board, y, x, &maxcap); break;
        case _WN: genFastN(board, y, x, &maxcap); break;
        case _WB: genFastB(board, y, x, &maxcap); break;
        case _WR: genFastR(board, y, x, &maxcap); break;
        case _WQ:
                  genFastR(board, y, x, &maxcap);
                  genFastB(board, y, x, &maxcap); break;
        case _WK: genFastK(board, y, x, &maxcap); break;
        default:;
        }
    }
    return maxcap;
}

MOVEINDEX gendeep(BOARD board, MOVELIST movelist, LEVEL depth)
{
    MOVEINDEX curr_index = 0;
    s5 x;
    s5 y;
    for (y = 7; y >= 0; y--)
    for (x = 0; x < 8; x++) {
	register int piece = board[y][x];
	if (piece <= 0)
		continue;
        switch (piece) {
        case _WP: genP(board, y, x, &curr_index, movelist); break;
        case _WN: genN(board, y, x, &curr_index, movelist); break;
        case _WB: genB(board, y, x, &curr_index, movelist); break;
        case _WR: genR(board, y, x, &curr_index, movelist); break;
        case _WQ:
#ifdef _Q0BLK
            if (glevel)
#endif
               genQ(board, y, x, &curr_index, movelist); break;
        case _WK: genK(board, y, x, &curr_index, movelist, depth); break;
        default:;
        }
    }
    return (curr_index);
}

void nonslider(BOARD board, s5 y, s5 x, s3 dy, s3 dx, MOVEINDEX *curr_index, MOVELIST movelist)
{
    if (y + dy < 0) return;
    if (y + dy > 7) return;
    if (x + dx < 0) return;
    if (x + dx > 7) return;
    if (board[y + dy][x + dx] <= 0)
        addm(y, x, y + dy, x + dx, curr_index, movelist);
}

void slider(BOARD board, s5 y, s5 x, s3 dy, s3 dx, MOVEINDEX *curr_index, MOVELIST movelist)
{
    s5 y1 = y;
    s5 x1 = x;
    while (1) {
        y1 += dy;
        x1 += dx;
        if (y1 < 0) return;
        if (y1 > 7) return;
        if (x1 < 0) return;
        if (x1 > 7) return;
        if (board[y1][x1] < 0) {
            addm(y, x, y1, x1, curr_index, movelist);
            return;
        }
        if (board[y1][x1] > 0)
            return;
        addm(y, x, y1, x1, curr_index, movelist);
    }
}

void init(ELAPSED *elapsed)
{
    elapsed->seconds = 0;
    elapsed->useconds = 0;
    elapsed->clock0 = clock();
    elapsed->clock1 = clock();
    elapsed->diffclock = 0;
}

void update(ELAPSED *elapsed)
{
    elapsed->clock1 = clock();
    elapsed->diffclock = (elapsed->clock1 - elapsed->clock0);
    if (elapsed->diffclock < 0)
        elapsed->diffclock =0;
    if (elapsed->diffclock > 655360000)
        elapsed->diffclock = 0;
    elapsed->useconds += elapsed->diffclock;
    elapsed->seconds += (elapsed->useconds / 1000000);
    elapsed->useconds = elapsed->useconds % 1000000;
    elapsed->clock0 = clock();
}

double dclock(ELAPSED *elapsed)
{
    return (double) (elapsed->seconds) + (double) (elapsed->useconds) / 1000000.0;
}

int board_cmp(BOARD src, BOARD dest)
{
    u5 x;
    u5 y;
    for (y = 0; y < 9; y++)
    for (x = 0; x < 8; x++)
    if (dest[y][x] != src[y][x])
        return (1);
    return (0);
}

void copy_board(BOARD src, BOARD dest)
{
    memcpy(dest, src, sizeof(BOARD));
}

void copy_move(MOVE src, MOVE dest)
{
    u5 u;
    for (u = 0; u < 6; u++)
        dest[u] = src[u];
}

BOARD *get_init(void)
{
    static BOARD init = {
        {_WR, _WN, _WB, _WQ, _WK, _WB, _WN, _WR, },
        {_WP, _WP, _WP, _WP, _WP, _WP, _WP, _WP, },
        {_UO, _UO, _UO, _UO, _UO, _UO, _UO, _UO, }, 
        {_UO, _UO, _UO, _UO, _UO, _UO, _UO, _UO, }, 
        {_UO, _UO, _UO, _UO, _UO, _UO, _UO, _UO, }, 
        {_UO, _UO, _UO, _UO, _UO, _UO, _UO, _UO, }, 
        {_BP, _BP, _BP, _BP, _BP, _BP, _BP, _BP, },
        {_BR, _BN, _BB, _BQ, _BK, _BB, _BN, _BR, },
        { 1, 1, 1, 1, 0, 0, 0, 0, },
    };
    return (&init);
}

void load(BOARD board)
{
    FILE *f;
    s5 pp;
    u5 x;
    u5 y;
    f = fopen(_BRDFILE, "r");
    if (!f)
        warn("Cannot open .brd file for read");
    for (y = 8; y > 0; y--)
    for (x = 0; x < 8; x++) {
        fscanf(f, "%d", &pp);
        board[y - 1][x] = (s3) pp;
    }
    for (x = 0; x < 8; x++)
        board[8][x] = (x < 4);
    fscanf(f, "%d", &stm);
    fclose(f);
    show_board(board, stdout);
    if (stm)
        transpose(board);
}

void save(BOARD board)
{
    FILE *f;
    s5 pp;
    s5 x;
    s5 y;
    f = fopen(_BRDFILE, "w");
    if (!f)
        warn("Cannot open .brd file for write");
    for (y = 8; y > 0; y--) {
    for (x = 0; x < 8; x++) {
	pp = (s5) board[y - 1][x];
	fprintf(f, "%2d ", pp);
    }
	fprintf(f, "\n");
    }
    fprintf(f, "%d\n", stm);
    fflush(stdout);
    fclose(f);
    if (stm)
        transpose(board);
}

s4 in_check(BOARD board)
{
    BOARD aux;
    MOVE curr_move;
    MOVEINDEX curr_index;
    MOVEINDEX max_index;
    MOVELIST movelist;
    copy_board(board, aux);
    transpose(aux);
    max_index = gendeep(aux, movelist, 0);
    for (curr_index = 0; curr_index < max_index; curr_index++) {
        copy_move(movelist[curr_index], curr_move);
        if (aux[(u5) curr_move[2]][(u5) curr_move[3]] == _BK)
        return (1);
    }
    return (0);
}

void makemove(BOARD src, MOVE move, BOARD dest)
{
    copy_board(src, dest);
#if defined(_BAEAGN_ANDROID)
    s3 moving_piece = dest[(u5) move[0]][(u5) move[1]];
    s3 captured_piece = dest[(u5) move[2]][(u5) move[3]];
    dest[8][4] = -1;
    if (captured_piece == _BR && move[2] == 7) {
        if (move[3] == 0) dest[8][2] = 0;
        if (move[3] == 7) dest[8][3] = 0;
    }
#endif
    if (dest[(u5) move[0]][(u5) move[1]] == _WK) {
        if (move[0] == 0)
        if (move[2] == 0)
        if (move[1] == 4) {
        if (move[3] == 2) {
            dest[0][0] = 0;
            dest[0][3] = _WR;
        }
        if (move[3] == 6) {
            dest[0][7] = 0;
            dest[0][5] = _WR;
        }
        }
        dest[8][0] = 0;
        dest[8][1] = 0;
    }
    if (dest[(u5) move[0]][(u5) move[1]] == _WR)
    if (move[0] == 0) {
        if (move[1] == 0)
        dest[8][0] = 0;
        if (move[1] == 7)
        dest[8][1] = 0;
    }
    if (dest[(u5) move[0]][(u5) move[1]] == _WP)
    if (move[0] == 6) {
        dest[(u5) move[2]][(u5) move[3]] = move[4] ? (u5) move[4] : _WQ;
        dest[(u5) move[0]][(u5) move[1]] = 0;
        transpose(dest);
        goto end;
    }
    if (dest[(u5) move[0]][(u5) move[1]] == _WP)
    if (move[0] == 4)
    if (move[1] != move[3])
    if (dest[(u5) move[0]][(u5) move[3]] == _BP)
        dest[(u5) move[0]][(u5) move[3]] = 0;
    dest[(u5) move[2]][(u5) move[3]] = dest[(u5) move[0]][(u5) move[1]];
    dest[(u5) move[0]][(u5) move[1]] = 0;
#if defined(_BAEAGN_ANDROID)
    if (moving_piece == _WP && move[0] == 1 && move[2] == 3 && move[1] == move[3])
        dest[8][4] = move[1];
#endif
    transpose(dest);
end:    ;
}

s4 move_cmp(MOVE src, MOVE dest)
{
    u5 u;
    for (u = 0; u < 4; u++)
    if (src[u] != dest[u])
        return (u + 1);
    return (0);
}

void show_move(MOVE move, BOARD board, u5 stm, char *buf)
/*
 * FIXME
 * What about promotions?!
 */
{
    BOARD aux;
    char *p;
    p = buf;
    switch (board[(u5) move[0]][(u5) move[1]]) {
    case 2: p += sprintf(p, "♘"); break;
    case 3: p += sprintf(p, "♗"); break;
    case 4: p += sprintf(p, "♖"); break;
    case 5: p += sprintf(p, "♕"); break;
    case 6: if ((move[1] == 4) && ((move[3] == 6) || (move[3] == 2))) {
        switch (move[3]) {
        case 6: p += sprintf(p, "O-O"); break;
        case 2: p += sprintf(p, "O-O-O"); break;
        default:;
        }
        return;
    } else p += sprintf(p, "♔"); break;
    default:;
    }
    p += sprintf(p, "%c", 97 + move[1]);
    if (stm)
        p += sprintf(p, "%d", 9 - (move[0] + 1));
    else
        p += sprintf(p, "%d", move[0] + 1);
    if (((board[(u5) move[0]][(u5) move[1]] == 1) && \
        (move[1] != move[3])) || \
        ((board[(u5) move[0]][(u5) move[1]] > 1) && \
        (board[(u5) move[2]][(u5) move[3]] < 0)))
        p += sprintf(p, "x");
    p += sprintf(p, "%c", 97 + move[3]);
    if (stm)
        p += sprintf(p, "%d", 9 - (move[2] + 1));
    else
        p += sprintf(p, "%d", move[2] + 1);
    makemove(board, move, aux);
    if (in_check(aux))
        p += sprintf(p, "+");
    (*p) = 0;
}

void show_board(BOARD board, FILE *f)
{
    s3 piece_symbol[80];
    wchar_t c;
    s3 s;
    s3 t;
    u5 x;
    u5 y;
    for (y = 0; y < 8; y++) {
        fprintf(f, "%d", (int) (8 - y));
    for (x = 0; x < 8; x++) {
        t = board[7 - y][x];
	s5 bg = 4 - 3 * ((x ^ y) & 1);
	s5 fg = 7 * (t > 0);
	switch (t) {
		case 0: fprintf(f, " . "); break;
		case 1: fprintf(f, " P "); break;
		case 2: fprintf(f, " N "); break;
		case 3: fprintf(f, " B "); break;
		case 4: fprintf(f, " R "); break;
		case 5: fprintf(f, " Q "); break;
		case 6: fprintf(f, " K "); break;
		case -1: fprintf(f, " p "); break;
		case -2: fprintf(f, " n "); break;
		case -3: fprintf(f, " b "); break;
		case -4: fprintf(f, " r "); break;
		case -5: fprintf(f, " q "); break;
		case -6: fprintf(f, " k "); break;
		default: warn("Wrong piece code");
	}
    }
        fprintf(f, "\n");
    }
    fprintf(f, "  a  b  c  d  e  f  g  h\n");
    fprintf(f, "\n");
    fflush(f);
}

void transpose(BOARD board)
{
    s3 t;
    u5 x;
    u5 y;
    for (y = 0; y < 4; y++)
    for (x = 0; x < 8; x++) {
        t = board[y][x];
        board[y][x] = board[7 - y][x];
        board[7 - y][x] = t;
    }
    for (y = 0; y < 8; y++)
    for (x = 0; x < 8; x++)
        board[y][x] = -board[y][x];
    t = board[8][0];
    board[8][0] = board[8][2];
    board[8][2] = t;
    t = board[8][1];
    board[8][1] = board[8][3];
    board[8][3] = t;
}

void setup_board(BOARD board)
{
	s5 x = 3;
	s5 y = 3;
	unsigned int symbol = 0;
	parse_fen(board);
	while (1) {
		printf("\033[2J");
		printf("\033[1;1H");
		show_board(board, stdout);
		system("cat start.fen");
		printf("enter square %d %c%d\n",
			stm, x + 97, y + 1);
		fflush(stdout);
		scanf("%u", &symbol);
		fflush(stdin);
		switch(symbol) {
			case 4: 
				return;
				break;
			case 20: board[y][x] = 0; break;
			case 31: 
			case 32:
			case 33:
			case 34:
			case 35:
			case 36:
				board[y][x] = symbol - 30;
				break;
			case 41:
			case 42:
			case 43:
			case 44:
			case 45:
			case 46:
				board[y][x] = 40 - symbol;
				break;
			case 51:
			case 52:
			case 53:
			case 54:
			case 55:
			case 56:
			case 57:
			case 58:
				x = symbol - 51;
				break;
			case 61:
			case 62:
			case 63:
			case 64:
			case 65:
			case 66:
			case 67:
			case 68:
				y = symbol - 61;
				break;
			case 70:
				copy_board(*get_init(), board);
				break;
			case 71:
				load(board);
				break;
			case 72:
				save(board);
				break;
			case 73:
				stm = 1 - stm;
				board[8][4] = stm;
				break;
			case 74:
				exit(0);
				break;
			case 75:
				transpose(board);
				break;
			case 76:
				parse_fen(board);
				break;
			default:;
		}
	}
}

void load_values(void)
{
    _VALUES[0] = 0;
    _VALUES[1] = 100;
    _VALUES[2] = 315;
    _VALUES[3] = 325;
    _VALUES[4] = 500;
    _VALUES[5] = 980;
}

int main_ANALYSIS(void) {
    srand(time(NULL));
    load_values();
    return analysis();
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        gmode = ANALYSIS;
    } else if (argc == 2) {
        if (!strcmp(argv[1], "analyze")) {
            gmode = ANALYSIS;
	} else if (!strcmp(argv[1], "go")) {
            gmode = GO;
	} else if (!strcmp(argv[1], "go-uci")) {
            gmode = GO;
            uci_output = 1;
	} else if (!strcmp(argv[1], "go-two")) {
            gmode = GO;
            uci_output = 1;
            two_candidate_output = 1;
	} else if (!strcmp(argv[1], "eval")) {
            gmode = EVAL;
        } else {
            gmode = NONE;
	}
    } else {
        gmode = NONE;
    }
    return main_ANALYSIS();
}

void warn(const char *msg)
{
    fprintf(stderr, "\nwarn %s\n", msg);
}

void parse_fen(BOARD board) {
  FILE *f;
  char castling[8] = "";
  char en_passant[3] = "";
  int x = 1;
  int y = 8;
  int ch;
  int pp;
  memset(board, 0, sizeof(BOARD));
  f = fopen("start.fen", "r");
  if (!f)
    warn("warn in parse_fen"); // Make sure 'warn' is defined
  while ((ch = fgetc(f)) != EOF && ch != ' ') {
    pp = 0;
    if ((ch >= '1') && (ch <= '8')) {
      while (ch > '0') {
        board[y - 1][x - 1] = 0;
        x++;
        ch--;
      }
      if (x == 9) {
        x = 1;
        y--;
        if (!y) {
	  ch = fgetc(f);
          goto end;
	}
        continue;
      }
    } else if (ch != '/') {
      switch (ch) {
        case 'p': pp = -1; break;
        case 'n': pp = -2; break;
        case 'b': pp = -3; break;
        case 'r': pp = -4; break;
        case 'q': pp = -5; break;
        case 'k': pp = -6; break;
        case 'P': pp = 1; break;
        case 'N': pp = 2; break;
        case 'B': pp = 3; break;
        case 'R': pp = 4; break;
        case 'Q': pp = 5; break;
        case 'K': pp = 6; break;
        default: pp = -8;
      }
      if (pp > -8)
        board[y - 1][x - 1] = pp;
      x++;
      if (x == 9) {
        x = 1;
        y--;
        if (!y) {
          ch = fgetc(f);
          goto end;
        }
      }
    }
  }

end:
  ch = fgetc(f);
  // Update stm based on the character read from FEN
  if (ch == 'w')
    stm = 0;
  else if (ch == 'b')
    stm = 1;
  else {
      warn("Cannot set `stm' variable");
  }
  if (fscanf(f, "%7s", castling) == 1) {
      board[8][0] = strchr(castling, 'Q') != NULL;
      board[8][1] = strchr(castling, 'K') != NULL;
      board[8][2] = strchr(castling, 'q') != NULL;
      board[8][3] = strchr(castling, 'k') != NULL;
  }
  board[8][4] = -1;
  if (fscanf(f, "%2s", en_passant) == 1 &&
      en_passant[0] >= 'a' && en_passant[0] <= 'h')
      board[8][4] = en_passant[0] - 'a';
  fclose(f);
}

void parse_pgn(void)
{
    if (system("/usr/games/pgn-extract -F start.pgn -w200 > pf") != 0) {
        // Handle error when pgn-extract fails
        fprintf(stderr, "Error running pgn-extract\n");
        return;
    }
    FILE *f = fopen("pf", "r");
    FILE *g = fopen("start.fen", "w");
    if (!f || !g) {
        fprintf(stderr, "Error opening files\n");
        if (f) fclose(f);
        if (g) fclose(g);
        return;
    }
    int ch;
    BOARD board;
    copy_board(*get_init(), board);
    while ((ch = fgetc(f)) != '{') {}
    while ((ch = fgetc(f)) != '"') {}
    while ((ch = fgetc(f)) != '"') fputc(ch, g);
    fclose(f);
    fclose(g);
    parse_fen(board);
    save(board);
}
