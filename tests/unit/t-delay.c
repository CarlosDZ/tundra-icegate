#include "delay.c"
#include "test.h"

static struct delays d;

int main(void) {
	CHECK(delay_after(1) == 0 && delay_after(2) == 2 && delay_after(4) == 2 &&
	          delay_after(5) == 20 && delay_after(50) == 20,
	      "no wait after the first failure, 2 s three times, then 20 s");
	long long now = 1000000;
	CHECK(delays_fail(&d, "ana", now) == 0 && delays_wait(&d, "ana", now) == 0,
	      "the first failure lets her try again at once");
	CHECK(delays_fail(&d, "ana", now) == 2000 &&
	          delays_wait(&d, "ana", now + 500) == 1500 &&
	          delays_wait(&d, "ana", now + 2000) == 0,
	      "the second makes her wait 2 s");
	delays_fail(&d, "ana", now);
	delays_fail(&d, "ana", now);
	CHECK(delays_fail(&d, "ana", now) == 20000, "the fifth, 20 s");
	CHECK(delays_wait(&d, "charlie", now) == 0, "each user has his own count");
	delays_ok(&d, "ana");
	CHECK(delays_wait(&d, "ana", now) == 0 && delays_fail(&d, "ana", now) == 0,
	      "getting it right starts again");
	return test_summary();
}
