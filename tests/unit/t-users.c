#include "test.h"
#include "users.c"

static const char shells[] = "# /etc/shells\n/bin/sh\n/bin/bash\n"
                             "/usr/bin/hermit\n/usr/bin/nologin\n";

static const char passwd[] =
    "root:x:0:0:root:/root:/bin/bash\n"
    "nobody:x:65534:65534:Unprivileged User:/var/empty:/usr/bin/nologin\n"
    "tundra-icegate:x:980:980::/var/empty:/usr/bin/nologin\n"
    "charlie:x:1000:1000:Charlie:/home/charlie:/usr/bin/hermit\n"
    "ana:x:1001:1001::/home/ana:/bin/bash\n"
    "ghost:x:1002:1002::/home/ghost:/usr/bin/nologin\n"
    "odd:x:1003:1003::/home/odd:/opt/zsh\n"
    "Bad:x:1004:1004::/home/bad:/bin/bash\n"
    "broken:x:10x5:1005::/home/broken:/bin/bash\n"
    "short:x:1006\n"
    "charlie:x:1007:1007::/home/c2:/bin/bash\n"
    "sixty:x:65534:1:::/bin/bash\n"
    "last:x:2000:2000::/home/last:/bin/sh";

int main(void) {
	struct user u[USERS_MAX];
	int n = users_human(passwd, sizeof(passwd) - 1, shells, sizeof(shells) - 1,
	                    u, USERS_MAX);
	CHECK(n == 3 && !strcmp(u[0].name, "charlie") && u[0].uid == 1000 &&
	          !strcmp(u[1].name, "ana") && !strcmp(u[2].name, "last") &&
	          u[2].uid == 2000,
	      "only people: uid from 1000, a shell of /etc/shells, a valid name");
	CHECK(users_find(u, n, "root") < 0 && users_find(u, n, "ghost") < 0 &&
	          users_find(u, n, "nobody") < 0,
	      "neither root, nor nologin, nor nobody");
	CHECK(users_by_uid(u, n, 1001) == 1 && users_by_uid(u, n, 0) < 0,
	      "a user by uid");
	CHECK(!strcmp(users_default(u, n, "ana"), "ana"),
	      "the last user who came in is the default");
	CHECK(!strcmp(users_default(u, n, "root"), "charlie") &&
	          !strcmp(users_default(u, n, NULL), "charlie"),
	      "else the person with the lowest uid");
	CHECK(users_default(u, 0, "ana") == NULL, "with no people, nobody");
	CHECK(users_name_ok("a-b_1", 5) && !users_name_ok("1a", 2) &&
	          !users_name_ok("a b", 3) && !users_name_ok("", 0),
	      "names are lower case letters, digits, - and _");
	return test_summary();
}
