#define NCURSES_WIDECHAR 1
#include <assert.h>
#include <err.h>
#include <locale.h>
#include <math.h>
#include <ncurses.h>
#include <stdlib.h>
#include <string.h>

#include <unistd.h> /* usleep */


#define MAX(a, b)				\
	((a) > (b) ? (a) : (b))


#define MIN(a, b)				\
	((a) < (b) ? (a) : (b))


struct vec4 {
	union {
		struct { float x, y, z, w; };
		float xs[4];
	};
};


struct tri {
	union {
		struct {
			struct vec4 v0;
			struct vec4 v1;
			struct vec4 v2;
		};
		struct vec4 vs[3];
	};
};


struct canvas {
	unsigned char *buf;
	size_t rows;
	size_t cols;
};


static void	pixel_draw(int x, int y);
static void	line_draw(int x0, int y0, int x1, int y1);
static void	tri_draw(const struct tri *t);
static void	tri_fill(const struct tri *t);
static void	blit(const struct canvas *c);


int
main(void)
{
	setlocale(LC_ALL, ""); /* FIXME setlocale() can fail */

	/* init ncuruses */
	initscr();
	cbreak();
	noecho();
	/* nodelay(stdscr, TRUE); */
	curs_set(0);
	scrollok(stdscr, FALSE);
	start_color();
	use_default_colors();
	for (int i = 1; i < COLORS; i ++)
		init_pair(i, i, -1);

	struct canvas c;
	c.rows = 512;
	c.cols = 2048;
	c.buf = calloc(c.rows * c.cols, sizeof (unsigned char));

	struct tri t0 = {.v0 = {.xs = {0, 0}},
			 .v1 = {.xs = {COLS-1, 0}},
			 .v2 = {.xs = {(COLS - 1) >> 1, LINES-1}}};

	struct tri t1 = {.v0 = {.xs = {0, LINES-1}},
			 .v1 = {.xs = {COLS-1, LINES-1}},
			 .v2 = {.xs = {(COLS - 1) >> 1, 0}}};

	struct tri t2 = {.v0 = {.xs = {(COLS-1) >> 1, 0}},
			 .v1 = {.xs = {4, (LINES - 1) >> 2}},
			 .v2 = {.xs = {(COLS - 1) - ((COLS - 1) >> 2), LINES-1}}};

	struct tri t3 = {.v0 = {.xs = {(COLS-1) >> 1, 0}},
			 .v1 = {.xs = {COLS-1, LINES - ((LINES - 1) >> 2)}},
			 .v2 = {.xs = {(COLS - 1) >> 2, LINES-1}}};


	tri_fill(&t0);
	getch();
	erase();

	tri_fill(&t1);
	getch();
	erase();

	tri_fill(&t2);
	getch();
	erase();

	tri_fill(&t3);
	getch();
	erase();

	endwin();
	return 0;
}


static
void
pixel_draw(int x, int y)
{
	static cchar_t wch;
	setcchar(&wch, L"\u2588", A_NORMAL, 0, NULL);

	if (x >= 0 && x < COLS && y >= 0 && y < LINES) {
		mvadd_wch(y, x, &wch);
		if (!isatty(2))
			fprintf(stderr, "(%d, %d) COLS: %d, LINES %d\n",
			    x, y, COLS, LINES);
	} else {
		endwin();
		errx(1, "Out-of-bounds draw at (%d, %d). COLS: %d, LINES %d",
		    x, y, COLS, LINES);
	}
}


/*
 * Draw a low-slope line. |dx| >= dy and x is the driving axis.
 */
static
void
_line_draw_low(int x0, int y0, int dx, int dy, int sx)
{
	int dy2     = 2 * dy;
	int dy2_dx2 = dy2 - (2 * dx); /* 2dy - 2dx */
	int e       = dy2 - dx;

	pixel_draw(x0, y0);
	while (dx--) {
		if (e >= 0) {
			y0++;
			e += dy2_dx2;
		} else {
			e += dy2;
		}
		x0 += sx;
		pixel_draw(x0, y0);
	};
}


/*
 * Draw a high-slope line. |dx| < dy and y is the driving axis.
 */
static
void
_line_draw_high(int x0, int y0, int dx, int dy, int sx)
{
	int dx2     = 2 * dx;
	int dx2_dy2 = dx2 - (2 * dy); /* 2dx - 2dy*/
	int e       = dx2 - dy;

	pixel_draw(x0, y0);
	while (dy--) {
		if (e >= 0 ) {
			x0 += sx;
			e += dx2_dy2;
		} else {
			e += dx2;
		}
		y0++;
		pixel_draw(x0, y0);
	};
}


/* Bresenham's. Inspired by Abrash's implementation in The Black Book. */
static
void
line_draw(int x0, int y0, int x1, int y1)
{
	/*
	 * Ensure dy >= 0.
	 * If (x0, y0) were translated to the origin, (x1, y1) would be in octant
	 * 0-3, mean that y will only be incremented as the line is drawn, never
	 * decremented.
	 */
	if (y0 > y1) {
		int tmp;
		tmp = x0;
		x0 = x1;
		x1 = tmp;

		tmp = y0;
		y0 = y1;
		y1 = tmp;
	}

	int dx = x1 - x0;
	int dy = y1 - y0;

	/*
	 * If dx > 0, then x0 < x1 and the line falls in octant 0-1.
	 * It will be drawn left-to-right, so the x step is +1.
	 */
	if (dx > 0) {
		/* 0 < m < 1 */
		if (dx > dy)
			_line_draw_low(x0, y0, dx, dy, 1);
		/* 1 < m */
		else
			_line_draw_high(x0, y0, dx, dy, 1);
	}
	/*
	 * If dx = 0, slope = 0, so draw a horizontal line.
	 */
	else if (dx == 0) {
		do pixel_draw(x0, y0++); while (dy--);
	}
	/*
	 * If dx < 0, then x0 <= x1 and the line falls in octant 2-3.
	 * By drawing it right-to-left instead and stepping x by -1
	 * the same procedures can be used as in octant 0-1.
	 */
	else {
		dx = -dx; /* dx = |dx| */
		if (dx > dy)
			_line_draw_low(x0, y0, dx, dy, -1);
		else
			_line_draw_high(x0, y0, dx, dy, -1);
	}
}


static
void
tri_draw(const struct tri *t)
{
	line_draw((int)t->v0.x, (int)t->v0.y, (int)t->v1.x, (int)t->v1.y);
	line_draw((int)t->v1.x, (int)t->v1.y, (int)t->v2.x, (int)t->v2.y);
	line_draw((int)t->v2.x, (int)t->v2.y, (int)t->v0.x, (int)t->v0.y);
}


static
void
tri_fill(const struct tri *t)
{
	/*
	 * Four-ish cases:
	 * 1. Bottom-flat.
	 * 2. Top-flat.
	 * 3. Other, which must be decomposed into a bottom- and top-flat.
	 * 4. It might worthwhile, but not necessary, to handle triangles
	 *    that are actually lines.
	 */

	struct tri t_sorted = *t;

	/* Sort triangle's vectors by y, using insertion sort. */
	for (int i = 1; i < 3; i++) {
		struct vec4 key = t_sorted.vs[i];
		int j = i - 1;
		while (j >= 0 && t_sorted.vs[j].y > key.y) {
			t_sorted.vs[j + 1] = t_sorted.vs[j];
			j--;
		}
		t_sorted.vs[j + 1] = key;
	}
	/* Now it is guaranteed that (t->v0.y) <= (t->v1.y) <= (t->v2.y) */

	if (t_sorted.v0.y == t_sorted.v1.y) {
		/* Flat bottom triangle. */
		attrset(COLOR_PAIR(1));
		tri_draw(&t_sorted);
	} else if (t_sorted.v1.y == t_sorted.v2.y) {
		/* Flat top triangle. */
		attrset(COLOR_PAIR(2));
		tri_draw(&t_sorted);
	} else {
		/* Irregular triangle that must be split in two. */
		struct vec4 v4 = {0};
		v4.y = t_sorted.v1.y;
		v4.x = t_sorted.v0.x
		       + ((t_sorted.v2.x-t_sorted.v0.x)*(t_sorted.v1.y-t_sorted.v0.y))
		       /  (t_sorted.v2.y - t_sorted.v0.y);

		struct tri flat_bot = { .vs = {v4, t_sorted.v1, t_sorted.v2}};
		struct tri flat_top = { .vs = {t_sorted.v0, t_sorted.v1, v4}};

		attrset(COLOR_PAIR(4));
		/* tri_draw(&t_sorted); */
		tri_draw(&flat_bot);
		tri_draw(&flat_top);
	}
}
