/* Host harness for the Dad Chat room core: checks the tokens, pill
 * labels, colours, selectability (never single-chat yourself) and
 * the node-id identity rule (BLE tail as fallback). Prints "ok" and exits 0 on success. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "muse_dadchat_room_core.h"

int main(void)
{
    /* Tokens round-trip, and an unknown tag (or a 1.3.1 file with no
     * tag) parses as NONE so the relay defaults it to the group. */
    assert(strcmp(dadchat_room_token(DADCHAT_ROOM_YOYO), "yoyo") == 0);
    assert(strcmp(dadchat_room_token(DADCHAT_ROOM_GROUP), "group") == 0);
    assert(strcmp(dadchat_room_token(DADCHAT_ROOM_DAD), "dad") == 0);
    assert(strcmp(dadchat_room_token(DADCHAT_ROOM_YOUBANG), "youbang") == 0);
    assert(strcmp(dadchat_room_token(DADCHAT_ROOM_YOUSHI), "youshi") == 0);
    assert(dadchat_room_token(DADCHAT_ROOM_NONE)[0] == '\0');
    assert(dadchat_room_token(DADCHAT_ROOM_COUNT)[0] == '\0');
    assert(dadchat_room_from_token("group") == DADCHAT_ROOM_GROUP);
    assert(dadchat_room_from_token("dad") == DADCHAT_ROOM_DAD);
    assert(dadchat_room_from_token("youbang") == DADCHAT_ROOM_YOUBANG);
    assert(dadchat_room_from_token("youshi") == DADCHAT_ROOM_YOUSHI);
    assert(dadchat_room_from_token("yoyo") == DADCHAT_ROOM_YOYO);
    assert(dadchat_room_from_token("") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_from_token("bogus") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_from_token(NULL) == DADCHAT_ROOM_NONE);

    /* Pill labels, in the gadget's wording (只找X, not the phone's
     * 只跟X), and the default is the group. */
    assert(strcmp(dadchat_room_pill_label(DADCHAT_ROOM_YOYO), "悠悠") == 0);
    assert(strcmp(dadchat_room_pill_label(DADCHAT_ROOM_GROUP), "全家群聊") == 0);
    assert(strcmp(dadchat_room_pill_label(DADCHAT_ROOM_DAD), "只找爸爸") == 0);
    assert(strcmp(dadchat_room_pill_label(DADCHAT_ROOM_YOUBANG), "只找佑邦") == 0);
    assert(strcmp(dadchat_room_pill_label(DADCHAT_ROOM_YOUSHI), "只找悠式") == 0);
    assert(DADCHAT_ROOM_DEFAULT == DADCHAT_ROOM_GROUP);

    /* Colours match the design; the group is a light grey on the
     * gadget's dark face (ink on the phone). */
    assert(dadchat_room_color(DADCHAT_ROOM_YOYO) == 0xd9480f);
    assert(dadchat_room_color(DADCHAT_ROOM_DAD) == 0x2f5d8a);
    assert(dadchat_room_color(DADCHAT_ROOM_YOUBANG) == 0x0f7a5c);
    assert(dadchat_room_color(DADCHAT_ROOM_YOUSHI) == 0xc05f06);
    assert(dadchat_room_color(DADCHAT_ROOM_GROUP) == 0xd8d8d8);
    assert(dadchat_room_color(DADCHAT_ROOM_NONE) == 0);

    /* Selectability: every room but your own; the group is always
     * pickable; a non-kid gadget picks nothing. */
    for (int r = 0; r < DADCHAT_ROOM_COUNT; r++) {
        assert(dadchat_room_selectable((dadchat_room_t)r, DADCHAT_ROOM_YOUBANG) ==
               (r != DADCHAT_ROOM_YOUBANG));
        assert(dadchat_room_selectable((dadchat_room_t)r, DADCHAT_ROOM_YOUSHI) ==
               (r != DADCHAT_ROOM_YOUSHI));
        assert(!dadchat_room_selectable((dadchat_room_t)r, DADCHAT_ROOM_NONE));
    }
    assert(!dadchat_room_selectable(DADCHAT_ROOM_NONE, DADCHAT_ROOM_YOUBANG));
    assert(!dadchat_room_selectable(DADCHAT_ROOM_COUNT, DADCHAT_ROOM_YOUBANG));
    assert(dadchat_room_selectable(DADCHAT_ROOM_GROUP, DADCHAT_ROOM_DAD));

    /* Identity from the BLE name's tail, the same rule the standby
     * name uses (424B98 -> Youbang, 424280 -> Youshi). */
    assert(dadchat_room_self_from_ble_tail("MuseGadget-424B98") == DADCHAT_ROOM_YOUBANG);
    assert(dadchat_room_self_from_ble_tail("MuseGadget-424b98") == DADCHAT_ROOM_YOUBANG);
    assert(dadchat_room_self_from_ble_tail("MuseGadget-424280") == DADCHAT_ROOM_YOUSHI);
    assert(dadchat_room_self_from_ble_tail("MuseGadget-123456") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_self_from_ble_tail("") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_self_from_ble_tail(NULL) == DADCHAT_ROOM_NONE);
    assert(dadchat_room_self_from_ble_tail("short") == DADCHAT_ROOM_NONE);

    /* Identity from the node id (1.3.3): the 1.3.2 bug was that the
     * BLE-only rule never mapped on either shipped gadget — the name
     * the tick sees falls back to "Muse" — so the pills, the replay
     * button, the shrunk disc and the standby name all stayed hidden.
     * The node id the backend already knows is the primary source
     * now; the BLE tail is only a fallback. */
    assert(dadchat_room_self_from_node_id("homelink-424b98") == DADCHAT_ROOM_YOUBANG);
    assert(dadchat_room_self_from_node_id("homelink-424B98") == DADCHAT_ROOM_YOUBANG);
    assert(dadchat_room_self_from_node_id("homelink-424280") == DADCHAT_ROOM_YOUSHI);
    assert(dadchat_room_self_from_node_id("gadget-424b98") == DADCHAT_ROOM_YOUBANG);
    assert(dadchat_room_self_from_node_id("homelink-123456") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_self_from_node_id("") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_self_from_node_id(NULL) == DADCHAT_ROOM_NONE);

    /* Resolution order: the node id wins; the BLE tail fills in when
     * the node id is unset or unmapped; NONE only when neither maps. */
    dadchat_room_set_self_node_id("homelink-424b98");
    assert(dadchat_room_self("Muse") == DADCHAT_ROOM_YOUBANG); /* the 1.3.2 failure, fixed */
    assert(dadchat_room_self(NULL) == DADCHAT_ROOM_YOUBANG);
    dadchat_room_set_self_node_id("homelink-424280");
    assert(dadchat_room_self("MuseGadget-424B98") == DADCHAT_ROOM_YOUSHI); /* node id wins over BLE */
    dadchat_room_set_self_node_id("homelink-123456");
    assert(dadchat_room_self("MuseGadget-424B98") == DADCHAT_ROOM_YOUBANG); /* unmapped id -> BLE fallback */
    dadchat_room_set_self_node_id("");
    assert(dadchat_room_self("MuseGadget-424280") == DADCHAT_ROOM_YOUSHI);
    assert(dadchat_room_self("Muse") == DADCHAT_ROOM_NONE);
    assert(dadchat_room_self(NULL) == DADCHAT_ROOM_NONE);
    dadchat_room_set_self_node_id(NULL);
    assert(dadchat_room_self("MuseGadget-424B98") == DADCHAT_ROOM_YOUBANG);

    /* The chatroom page (1.3.4): fail open — every room shows when
     * the kid is unknown; a known kid never sees their own room. */
    for (int r = 0; r < DADCHAT_ROOM_COUNT; r++) {
        assert(dadchat_room_page_visible((dadchat_room_t)r, DADCHAT_ROOM_YOUBANG) ==
               (r != DADCHAT_ROOM_YOUBANG));
        assert(dadchat_room_page_visible((dadchat_room_t)r, DADCHAT_ROOM_YOUSHI) ==
               (r != DADCHAT_ROOM_YOUSHI));
        assert(dadchat_room_page_visible((dadchat_room_t)r, DADCHAT_ROOM_NONE));
    }
    assert(!dadchat_room_page_visible(DADCHAT_ROOM_NONE, DADCHAT_ROOM_YOUBANG));
    assert(!dadchat_room_page_visible(DADCHAT_ROOM_COUNT, DADCHAT_ROOM_NONE));

    /* The node id the page's diagnostic line shows: the pushed value,
     * or "" until main pushes it. */
    dadchat_room_set_self_node_id("homelink-424b98");
    assert(strcmp(dadchat_room_self_node_id(), "homelink-424b98") == 0);
    dadchat_room_set_self_node_id(NULL);
    assert(dadchat_room_self_node_id()[0] == '\0');

    /* Standby date-line names. */
    assert(strcmp(dadchat_room_person_name(DADCHAT_ROOM_YOUBANG), "Youbang") == 0);
    assert(strcmp(dadchat_room_person_name(DADCHAT_ROOM_YOUSHI), "Youshi") == 0);
    assert(strcmp(dadchat_room_person_name(DADCHAT_ROOM_GROUP), "") == 0);
    assert(strcmp(dadchat_room_person_name(DADCHAT_ROOM_NONE), "") == 0);

    printf("ok\n");
    return 0;
}
