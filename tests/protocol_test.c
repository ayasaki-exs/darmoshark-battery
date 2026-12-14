// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Host-side vectors for darmoshark_protocol.h.
 *
 * These are the same facts the Rust codec's tests assert in OpenLogi:
 *  - the handshake is `[1, 0, 129, 1]`, its checksum byte is 30 and the whole
 *    report sums to 0xa1;
 *  - the 2.4 GHz mode sets bit 6;
 *  - `dms` reads the percentage at resp[6], `dms_v2` at resp[11].
 */
#include <stdio.h>
#include <string.h>

#include "darmoshark_protocol.h"

static int failures;

#define CHECK(cond)                                                            \
	do {                                                                   \
		if (!(cond)) {                                                 \
			fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
				#cond);                                        \
			failures++;                                            \
		}                                                              \
	} while (0)

int main(void)
{
	ds_u8 out[DS_REPORT_LEN];
	ds_u8 resp[DS_REPORT_LEN];
	ds_u8 telink[DS_TELINK_REPORT_LEN];
	ds_u8 percent = 0;
	unsigned int i;
	unsigned int sum;

	/* USB handshake. */
	darmoshark_build_power(out, 0);
	CHECK(out[0] == 1);
	CHECK(out[1] == 0);
	CHECK(out[2] == 129);
	CHECK(out[3] == 1);
	CHECK(out[DS_REPORT_LEN - 1] == 30);
	sum = 0;
	for (i = 0; i < DS_REPORT_LEN; i++)
		sum += out[i];
	CHECK((sum & 0xff) == DS_CHECKSUM_TARGET);

	/* 2.4 GHz through the receiver. */
	darmoshark_build_power(out, 1);
	CHECK(out[0] == (1 | DS_WIRELESS_FLAG));
	sum = 0;
	for (i = 0; i < DS_REPORT_LEN; i++)
		sum += out[i];
	CHECK((sum & 0xff) == DS_CHECKSUM_TARGET);

	/* Response matching masks the work-mode bit. */
	memset(resp, 0, sizeof(resp));
	resp[0] = 1;
	resp[3] = 1;
	CHECK(darmoshark_is_power_response(resp, DS_REPORT_LEN));
	resp[0] = 0x41;
	CHECK(darmoshark_is_power_response(resp, DS_REPORT_LEN));
	resp[0] = 4;
	CHECK(!darmoshark_is_power_response(resp, DS_REPORT_LEN));
	resp[0] = 1;
	CHECK(!darmoshark_is_power_response(resp, 3));

	/* `dms` layout: percentage at resp[6]. */
	memset(resp, 0, sizeof(resp));
	resp[5] = 1;
	resp[6] = 42;
	resp[7] = 2;
	resp[10] = 3;
	CHECK(darmoshark_parse_power(resp, DS_REPORT_LEN, &percent));
	CHECK(percent == 42);

	/* `dms_v2` layout: percentage at resp[11]. */
	memset(resp, 0, sizeof(resp));
	resp[6] = 0x15;
	resp[7] = 0x19;
	resp[10] = 3;
	resp[11] = 77;
	CHECK(darmoshark_parse_power(resp, DS_REPORT_LEN, &percent));
	CHECK(percent == 77);

	/* An impossible percentage and a short report are not readings. */
	memset(resp, 0, sizeof(resp));
	resp[6] = 200;
	CHECK(!darmoshark_parse_power(resp, DS_REPORT_LEN, &percent));
	CHECK(!darmoshark_parse_power(resp, 11, &percent));

	/* Telink bond primer command `[0x51, 0x03, 0, ...]`. */
	darmoshark_build_telink_feature(telink, DS_TELINK_OP_BOND);
	CHECK(telink[0] == DS_TELINK_REPORT_ID);
	CHECK(telink[1] == DS_TELINK_OP_BOND);
	for (i = 2; i < DS_TELINK_REPORT_LEN; i++)
		CHECK(telink[i] == 0);

	/* Telink identify/battery command `[0x51, 0x06, 0, ...]`. */
	darmoshark_build_telink_feature(telink, DS_TELINK_OP_IDENTIFY);
	CHECK(telink[0] == DS_TELINK_REPORT_ID);
	CHECK(telink[1] == DS_TELINK_OP_IDENTIFY);
	for (i = 2; i < DS_TELINK_REPORT_LEN; i++)
		CHECK(telink[i] == 0);

	/* Telink echo matching. */
	CHECK(darmoshark_is_telink_echo(telink, DS_TELINK_REPORT_LEN,
					DS_TELINK_OP_IDENTIFY));
	CHECK(!darmoshark_is_telink_echo(telink, DS_TELINK_REPORT_LEN,
					 DS_TELINK_OP_BOND));
	CHECK(!darmoshark_is_telink_echo(telink, 1, DS_TELINK_OP_IDENTIFY));
	telink[0] = 0x52;
	CHECK(!darmoshark_is_telink_echo(telink, DS_TELINK_REPORT_LEN,
					 DS_TELINK_OP_IDENTIFY));

	/* Telink valid identify response with 87% battery. */
	memset(telink, 0, sizeof(telink));
	telink[0] = DS_TELINK_REPORT_ID;
	telink[1] = DS_TELINK_OP_IDENTIFY;
	telink[2] = DS_TELINK_STATUS_OK;
	telink[4] = 0x8a;
	telink[5] = 0x24;
	telink[6] = 0x12;
	telink[7] = 0xff;
	telink[8] = 0x09;
	telink[9] = 0x02;
	telink[11] = 87;
	percent = 0;
	CHECK(darmoshark_parse_telink_power(telink, DS_TELINK_REPORT_LEN,
					    &percent));
	CHECK(percent == 87);

	/* Telink invalid cases: 0%, >100%, bad status, wrong opcode, short. */
	telink[11] = 0;
	CHECK(!darmoshark_parse_telink_power(telink, DS_TELINK_REPORT_LEN,
					     &percent));
	telink[11] = 101;
	CHECK(!darmoshark_parse_telink_power(telink, DS_TELINK_REPORT_LEN,
					     &percent));
	telink[11] = 87;
	telink[2] = 0;
	CHECK(!darmoshark_parse_telink_power(telink, DS_TELINK_REPORT_LEN,
					     &percent));
	telink[2] = DS_TELINK_STATUS_OK;
	telink[1] = DS_TELINK_OP_BOND;
	CHECK(!darmoshark_parse_telink_power(telink, DS_TELINK_REPORT_LEN,
					     &percent));
	telink[1] = DS_TELINK_OP_IDENTIFY;
	CHECK(!darmoshark_parse_telink_power(telink, 11, &percent));

	/* 2023:f006 request `[0, 0, 0, 2, 2, 0, 0x83, 0, ...]`, 65 bytes. */
	{
		ds_u8 m4k[DS_M4K_REPORT_LEN];

		darmoshark_build_m4k_battery(m4k);
		CHECK(m4k[0] == 0);
		CHECK(m4k[1] == 0);
		CHECK(m4k[2] == 0);
		CHECK(m4k[3] == 2);
		CHECK(m4k[4] == 2);
		CHECK(m4k[5] == 0);
		CHECK(m4k[6] == 0x83);
		for (i = 7; i < DS_M4K_REPORT_LEN; i++)
			CHECK(m4k[i] == 0);
	}

	/* Captured 2023:f006 reply: echo 02 02 83, byte 8 = 0x64 (100%). */
	{
		static const ds_u8 m4k_reply[DS_M4K_REPORT_LEN] = {
			0x00, 0xa1, 0x00, 0x02, 0x02, 0x00, 0x83, 0x00, 0x64,
		};
		ds_u8 reply[DS_M4K_REPORT_LEN];

		memset(reply, 0, sizeof(reply));
		memcpy(reply, m4k_reply, sizeof(m4k_reply));
		percent = 0;
		CHECK(darmoshark_is_m4k_battery_echo(reply, DS_M4K_REPORT_LEN));
		CHECK(darmoshark_parse_m4k_battery(reply, DS_M4K_REPORT_LEN,
						   &percent));
		CHECK(percent == 100);

		/* A 37% reading at the same offset. */
		reply[8] = 37;
		CHECK(darmoshark_parse_m4k_battery(reply, DS_M4K_REPORT_LEN,
						   &percent));
		CHECK(percent == 37);

		/* Invalid readings: 0 means no reading, >100 is impossible. */
		reply[8] = 0;
		CHECK(!darmoshark_parse_m4k_battery(reply, DS_M4K_REPORT_LEN,
						    &percent));
		reply[8] = 101;
		CHECK(!darmoshark_parse_m4k_battery(reply, DS_M4K_REPORT_LEN,
						    &percent));
		reply[8] = 100;

		/* A reply that does not echo the request is not a reading. */
		reply[3] = 0x01;
		CHECK(!darmoshark_is_m4k_battery_echo(reply, DS_M4K_REPORT_LEN));
		CHECK(!darmoshark_parse_m4k_battery(reply, DS_M4K_REPORT_LEN,
						    &percent));
		reply[3] = 0x02;
		reply[6] = 0x82;
		CHECK(!darmoshark_parse_m4k_battery(reply, DS_M4K_REPORT_LEN,
						    &percent));
		reply[6] = 0x83;

		/* Too short to contain byte 8. */
		CHECK(!darmoshark_parse_m4k_battery(reply, 8, &percent));
	}

	if (failures) {
		fprintf(stderr, "%d check(s) failed\n", failures);
		return 1;
	}

	printf("protocol vectors OK\n");
	return 0;
}
