/* Host harness for the Dad Chat replay core: checks the family-voice
 * path rule, the basename split, the 20-entry / 2 MB rotation and
 * the index file round-trip. Prints "ok" and exits 0 on success. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "dadchat_replay_core.h"

static void add_n(dadchat_replay_index_t *idx, const char *base, uint32_t bytes)
{
    assert(dadchat_replay_index_add(idx, base, 1, bytes, 1700000000, "爸爸"));
}

int main(void)
{
    /* Only the relay's out/ directory is a family voice note; the
     * chime (one level up) and everything else is not. */
    assert(dadchat_replay_is_family_voice("workspace/gadget-audio/dad-chat/out/abc.mp3"));
    assert(dadchat_replay_is_family_voice("/workspace/gadget-audio/dad-chat/out/abc.mp3"));
    assert(!dadchat_replay_is_family_voice("workspace/gadget-audio/dad-chat/chime.mp3"));
    assert(!dadchat_replay_is_family_voice("workspace/gadget-audio/dad-chat/out/"));
    assert(!dadchat_replay_is_family_voice("workspace/gadget-ebook/oomm-ch01-a.mp3"));
    assert(!dadchat_replay_is_family_voice(NULL));
    assert(!dadchat_replay_is_family_voice(""));

    /* Basename split and part names. */
    char base[64];
    int part = 0;
    assert(dadchat_replay_split_basename("abc-123.mp3", base, sizeof(base), &part));
    assert(strcmp(base, "abc-123") == 0 && part == 1);
    assert(dadchat_replay_split_basename("abc-123-part2.mp3", base, sizeof(base), &part));
    assert(strcmp(base, "abc-123") == 0 && part == 2);
    assert(!dadchat_replay_split_basename("abc-123.wav", base, sizeof(base), &part));
    assert(!dadchat_replay_split_basename("abc-part0.mp3", base, sizeof(base), &part));
    assert(!dadchat_replay_split_basename("abc-part9.mp3", base, sizeof(base), &part));
    assert(!dadchat_replay_split_basename(".mp3", base, sizeof(base), &part));
    char name[80];
    assert(dadchat_replay_part_name(name, sizeof(name), "abc", 1, 1));
    assert(strcmp(name, "abc.mp3") == 0);
    assert(dadchat_replay_part_name(name, sizeof(name), "abc", 2, 3));
    assert(strcmp(name, "abc-part2.mp3") == 0);
    assert(!dadchat_replay_part_name(name, sizeof(name), "abc", 2, 1));
    assert(!dadchat_replay_part_name(name, sizeof(name), "abc", 0, 2));

    /* Rotation: the 21st message evicts the oldest; the newest stays. */
    dadchat_replay_index_t idx;
    dadchat_replay_index_init(&idx);
    assert(dadchat_replay_index_newest(&idx) == NULL);
    for (int i = 0; i < 21; i++) {
        char b[16];
        snprintf(b, sizeof(b), "m%02d", i);
        add_n(&idx, b, 1000);
    }
    assert(idx.count == DADCHAT_REPLAY_MAX_ENTRIES);
    assert(strcmp(idx.entries[0].base, "m01") == 0);
    assert(strcmp(dadchat_replay_index_newest(&idx)->base, "m20") == 0);
    assert(idx.total_bytes == 20 * 1000);

    /* Byte cap: big notes evict the oldest until the total fits. */
    dadchat_replay_index_init(&idx);
    add_n(&idx, "big1", 1500000);
    add_n(&idx, "big2", 1500000);
    assert(idx.count == 1);
    assert(strcmp(idx.entries[0].base, "big2") == 0);
    assert(idx.total_bytes == 1500000);

    /* Multi-part: parts of the newest message append to one entry;
     * a re-pushed part is a no-op; a new message starts a new entry. */
    dadchat_replay_index_init(&idx);
    assert(dadchat_replay_index_add(&idx, "long", 1, 300000, 1700000100, "爸爸"));
    assert(dadchat_replay_index_add(&idx, "long", 2, 300000, 1700000110, "爸爸"));
    assert(idx.count == 1 && idx.entries[0].parts == 2);
    assert(idx.entries[0].bytes == 600000);
    assert(dadchat_replay_index_add(&idx, "long", 2, 300000, 1700000120, "爸爸"));
    assert(idx.count == 1 && idx.entries[0].parts == 2 && idx.entries[0].bytes == 600000);
    assert(!dadchat_replay_index_add(&idx, "long", 4, 1000, 1700000130, "爸爸"));
    assert(dadchat_replay_index_add(&idx, "next", 1, 1000, 1700000140, "爸爸"));
    assert(idx.count == 2);
    assert(!dadchat_replay_index_add(&idx, "", 1, 1000, 0, "爸爸"));
    assert(!dadchat_replay_index_add(&idx, "x", 0, 1000, 0, "爸爸"));
    assert(!dadchat_replay_index_add(&idx, "x", 1, 0, 0, "爸爸"));

    /* Index file round-trip, including a malformed line and the cap
     * repair on load. */
    char saved[2048];
    size_t n = dadchat_replay_index_save(&idx, saved, sizeof(saved));
    assert(n > 0);
    dadchat_replay_index_t back;
    assert(dadchat_replay_index_load(&back, saved));
    assert(back.count == 2);
    assert(strcmp(back.entries[0].base, "long") == 0 && back.entries[0].parts == 2);
    assert(back.entries[0].bytes == 600000);
    assert(strcmp(back.entries[1].base, "next") == 0);
    assert(back.total_bytes == 601000);
    char mixed[2200];   /* "garbage line\n" + the whole saved index */
    snprintf(mixed, sizeof(mixed), "garbage line\n%s", saved);
    assert(dadchat_replay_index_load(&back, mixed));
    assert(back.count == 2);
    assert(!dadchat_replay_index_load(&back, "garbage\nonly\n"));

    printf("ok\n");
    return 0;
}
