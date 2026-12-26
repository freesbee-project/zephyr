/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/ztest.h>

#include "ieee802154_tlsr8258_radio_op.h"

static struct tlsr8258_ack_record record;
static uint32_t waited_us;
static uint32_t ack_arrives_us;
static uint8_t delivered[TLSR8258_ACK_PSDU_LEN];
static int deliveries;

static void fake_wait(uint32_t us)
{
	waited_us += us;
	if (waited_us == ack_arrives_us) {
		record.valid = true;
	}
}

static int fake_deliver(void *ctx, const uint8_t *psdu)
{
	ARG_UNUSED(ctx);
	memcpy(delivered, psdu, sizeof(delivered));
	deliveries++;
	return 0;
}

static int ack_wait(uint8_t seq)
{
	return tlsr8258_radio_op_ack_wait(&record, seq, 100u, 20u, fake_wait, fake_deliver, NULL);
}

static void ack_reset(void *fixture)
{
	ARG_UNUSED(fixture);
	record = (struct tlsr8258_ack_record){0};
	waited_us = 0u;
	ack_arrives_us = 0u;
	deliveries = 0;
}

ZTEST(tlsr8258_radio_op, test_ack_received_is_delivered_once)
{
	record.seq = 0x2a;
	ack_arrives_us = 60u;

	zassert_equal(ack_wait(0x2a), 0);
	zassert_equal(deliveries, 1);
	zassert_equal(delivered[0], 0x02);
	zassert_equal(delivered[2], 0x2a);
	zassert_equal(waited_us, 60u);
}

ZTEST(tlsr8258_radio_op, test_ack_frame_pending_is_passed_on)
{
	record.seq = 0x2a;
	record.frame_pending = true;
	record.valid = true;

	zassert_equal(ack_wait(0x2a), 0);
	zassert_equal(delivered[0], 0x12);
}

ZTEST(tlsr8258_radio_op, test_missing_ack_times_out)
{
	zassert_equal(ack_wait(0x2a), -ENOMSG);
	zassert_equal(deliveries, 0);
	zassert_equal(waited_us, 100u);
}

ZTEST(tlsr8258_radio_op, test_ack_of_another_frame_times_out)
{
	record.seq = 0x29;
	record.valid = true;

	zassert_equal(ack_wait(0x2a), -ENOMSG);
	zassert_equal(deliveries, 0);
}

ZTEST(tlsr8258_radio_op, test_tx_success_with_post_rx_enters_waiting_state)
{
	struct tlsr8258_radio_op op;

	tlsr8258_radio_op_reset(&op);
	tlsr8258_radio_op_prepare_tx(&op, 0x2a, true, true);

	zassert_true(tlsr8258_radio_op_on_tx_success(&op) == false);
	zassert_equal(op.state, TLSR8258_RADIO_OP_WAITING_POST_TX_RX);
}

ZTEST(tlsr8258_radio_op, test_tx_success_without_post_rx_completes_immediately)
{
	struct tlsr8258_radio_op op;

	tlsr8258_radio_op_reset(&op);
	tlsr8258_radio_op_prepare_tx(&op, 0x2a, false, false);

	zassert_true(tlsr8258_radio_op_on_tx_success(&op));
	zassert_equal(op.state, TLSR8258_RADIO_OP_COMPLETE_OK);
	zassert_equal(tlsr8258_radio_op_result_errno(&op), 0);
}

ZTEST(tlsr8258_radio_op, test_ack_without_pending_completes_operation)
{
	struct tlsr8258_radio_op op;

	tlsr8258_radio_op_reset(&op);
	tlsr8258_radio_op_prepare_tx(&op, 0x2a, true, true);
	(void)tlsr8258_radio_op_on_tx_success(&op);

	zassert_true(tlsr8258_radio_op_on_rx(&op, true, false, false));
	zassert_equal(tlsr8258_radio_op_result_errno(&op), 0);
}

ZTEST(tlsr8258_radio_op, test_ack_with_pending_waits_for_follow_up_response)
{
	struct tlsr8258_radio_op op;

	tlsr8258_radio_op_reset(&op);
	tlsr8258_radio_op_prepare_tx(&op, 0x2a, true, true);
	(void)tlsr8258_radio_op_on_tx_success(&op);

	zassert_true(!tlsr8258_radio_op_on_rx(&op, true, true, false));
	zassert_equal(op.state, TLSR8258_RADIO_OP_WAITING_POST_TX_RX);
	zassert_true(op.ack_seen);
	zassert_true(op.ack_pending);
	zassert_true(tlsr8258_radio_op_on_rx(&op, false, false, true));
	zassert_equal(op.state, TLSR8258_RADIO_OP_COMPLETE_OK);
	zassert_equal(tlsr8258_radio_op_result_errno(&op), 0);
}

ZTEST(tlsr8258_radio_op, test_tx_error_completes_with_supplied_errno)
{
	struct tlsr8258_radio_op op;

	tlsr8258_radio_op_reset(&op);
	tlsr8258_radio_op_prepare_tx(&op, 0x2a, true, true);
	tlsr8258_radio_op_on_tx_error(&op, -EIO);

	zassert_equal(op.state, TLSR8258_RADIO_OP_COMPLETE_ERROR);
	zassert_equal(tlsr8258_radio_op_result_errno(&op), -EIO);
}

ZTEST(tlsr8258_radio_op, test_timeout_maps_to_eagain)
{
	struct tlsr8258_radio_op op;

	tlsr8258_radio_op_reset(&op);
	tlsr8258_radio_op_prepare_tx(&op, 0x2a, false, true);
	(void)tlsr8258_radio_op_on_tx_success(&op);
	tlsr8258_radio_op_on_timeout(&op);

	zassert_equal(op.state, TLSR8258_RADIO_OP_COMPLETE_NO_RX);
	zassert_equal(tlsr8258_radio_op_result_errno(&op), -EAGAIN);
}

ZTEST_SUITE(tlsr8258_radio_op, NULL, NULL, ack_reset, NULL, NULL);
