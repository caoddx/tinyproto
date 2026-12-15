/*
    Copyright 2019-2024 (C) Alexey Dynda

    This file is part of Tiny Protocol Library.

    GNU General Public License Usage

    Protocol Library is free software: you can redistribute it and/or modify
    it under the terms of the GNU Lesser General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    Protocol Library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public License
    along with Protocol Library.  If not, see <http://www.gnu.org/licenses/>.

    Commercial License Usage

    Licensees holding valid commercial Tiny Protocol licenses may use this file in
    accordance with the commercial license agreement provided in accordance with
    the terms contained in a written agreement between you and Alexey Dynda.
    For further information contact via email on github account.
*/

#include "tiny_fd_i_queue_control_int.h"

#include "tiny_fd.h"
#include "tiny_fd_int.h"
#include "tiny_fd_defines_int.h"
#include "tiny_fd_peers_int.h"

///////////////////////////////////////////////////////////////////////////////

bool __i_queue_control_confirm_sent_frames(i_queue_control_t *control, uint8_t nr, on_i_frame_to_process_cb_t cb, void *ctx)
{
    // Repeat the loop for all frames that are not confirmed yet till we reach N(r)
    while ( nr != control->tx_state.confirm_ns )
    {
        // if we reached the last sent frame index, but we have something to confirm
        // it means that remote side is out of sync.
        if ( !__i_queue_control_has_unconfirmed_frames(control) )
        {
            // TODO: Out of sync
            // No solution for this part yet.
            LOG(TINY_LOG_CRIT, "[%p] Confirmation contains wrong N(r). Remote side is out of sync\n", control);
            break;
        }
        if ( !cb(ctx, control->tx_state.confirm_ns) )
        {
            // This should never happen !!!
            // TODO: Add error processing
            LOG(TINY_LOG_ERR, "[%p] The frame cannot be confirmed: %02X\n", control, __i_queue_control_get_next_frame_to_confirm( control ));
        }
        control->tx_state.confirm_ns = (control->tx_state.confirm_ns + 1) & seq_bits_mask;
    }

    // 确认推进后修正 next_ns：见 __i_queue_control_clamp_next_ns() 的说明。
    // 少了这一步，"重传回退"与"迟到确认"交错一次就会让链路永久停摆。
    __i_queue_control_clamp_next_ns( control );

    LOG(TINY_LOG_DEB, "[%p] Last confirmed frame: %02X\n", control, control->tx_state.confirm_ns);
    // Check if we can accept new frames from the application.
    return !__i_queue_control_tx_full( control );
}

///////////////////////////////////////////////////////////////////////////////

bool __i_queue_control_restransmit_frame(i_queue_control_t *control, uint8_t nr, on_i_frame_to_process_cb_t cb, void *ctx)
{
    // First, we need to check if that is possible. Maybe remote side is not in sync
    while ( control->tx_state.next_ns != nr )
    {
        if ( control->tx_state.confirm_ns == control->tx_state.next_ns )
        {
            // cb(ctx, nr);
            // consider here that remote side is not in sync, we cannot perform request
            /*
            LOG(TINY_LOG_CRIT, "[%p] Remote side not in sync\n", handle);
            tiny_fd_u_frame_t frame = {
                .header.address = __peer_to_address_field( handle, peer ) | HDLC_CR_BIT,
                .header.control = HDLC_U_FRAME_TYPE_FRMR | HDLC_U_FRAME_BITS,
                .data1 = control,
                .data2 = (handle->peers[peer].next_nr << 5) | (__i_queue_control_get_next_frame_to_send(handle, peer) << 1),
            };
            // Send 2-byte header + 2 extra bytes
            __put_u_s_frame_to_tx_queue(handle, TINY_FD_QUEUE_U_FRAME, &frame, 4);*/
            break;
        }
        control->tx_state.next_ns = (control->tx_state.next_ns - 1) & seq_bits_mask;
    }
    LOG(TINY_LOG_DEB, "[%p] N(s) is set to %02X\n", control, control->tx_state.next_ns);
//    tiny_events_set(&handle->events, FD_EVENT_TX_DATA_AVAILABLE);
    return false;
}

///////////////////////////////////////////////////////////////////////////////

uint8_t __i_queue_control_get_next_frame_to_send(i_queue_control_t *control)
{
    return control->tx_state.next_ns;
}

///////////////////////////////////////////////////////////////////////////////

void __i_queue_control_move_to_next_ns(i_queue_control_t *control)
{
    control->tx_state.next_ns = (control->tx_state.next_ns + 1) & seq_bits_mask;
}

///////////////////////////////////////////////////////////////////////////////

void __i_queue_control_move_to_previous_ns(i_queue_control_t *control)
{
    control->tx_state.next_ns = (control->tx_state.next_ns - 1) & seq_bits_mask;
}

///////////////////////////////////////////////////////////////////////////////

// V(S) 不变量：next_ns 必须落在 [confirm_ns, last_ns] 区间内（环形）。
//
// 重传路径 __resend_all_unconfirmed_frames() 会把 next_ns 回退到当时的
// confirm_ns 以便整段重发；若紧接着收到的是一个**迟到的** RR/REJ，它把
// confirm_ns 推进过了那个回退点，next_ns 就落到已被确认并释放的序号上。
// 此后 tiny_fd_get_next_i_frame() 按 N(S) == next_ns 精确查槽恒返回 NULL，
// 发送侧退化为只回 RR（日志 NOTHING TO SEND TO primary），直到队列槽耗尽
// 报 PUT frame timeout —— 链路静默卡死，且不会自愈。
//
// 越界时把 next_ns 提回 confirm_ns：已确认的帧无需重发，未确认的从
// confirm_ns 起重发正是正确起点。
void __i_queue_control_clamp_next_ns(i_queue_control_t *control)
{
    uint8_t span = (control->tx_state.last_ns - control->tx_state.confirm_ns) & seq_bits_mask;
    uint8_t pos  = (control->tx_state.next_ns - control->tx_state.confirm_ns) & seq_bits_mask;

    if ( pos > span )
    {
        control->tx_state.next_ns = control->tx_state.confirm_ns;
    }
}

///////////////////////////////////////////////////////////////////////////////

bool __i_queue_control_has_unconfirmed_frames(i_queue_control_t *control)
{
    return (control->tx_state.confirm_ns != control->tx_state.last_ns);
}

///////////////////////////////////////////////////////////////////////////////

bool __all_frames_are_sent(i_queue_control_t *control)
{
    return (control->tx_state.last_ns == control->tx_state.next_ns);
}

///////////////////////////////////////////////////////////////////////////////

bool __i_queue_control_tx_full(i_queue_control_t *control)
{
    uint8_t next_last_ns = (control->tx_state.last_ns + 1) & seq_bits_mask;
    bool can_accept = next_last_ns != control->tx_state.confirm_ns;
    return !can_accept;
}

///////////////////////////////////////////////////////////////////////////////

bool __put_i_frame_to_tx_queue(tiny_fd_handle_t handle, uint8_t peer, const void *data, int len)
{
    tiny_fd_frame_info_t *slot = tiny_fd_queue_allocate( &handle->frames.i_queue, TINY_FD_QUEUE_I_FRAME, (const uint8_t *)data, len );
    // Check if space is actually available
    if ( slot != NULL )
    {
        LOG(TINY_LOG_DEB, "[%p] QUEUE I-PUT: [%02X] [%02X]\n", handle, slot->header.address, slot->header.control);
        slot->header.address = __peer_to_address_field( handle, peer );
        slot->header.control = handle->peers[peer].i_queue_control.tx_state.last_ns << 1;
        handle->peers[peer].i_queue_control.tx_state.last_ns = (handle->peers[peer].i_queue_control.tx_state.last_ns + 1) & seq_bits_mask;
        tiny_events_set(&handle->events, FD_EVENT_TX_DATA_AVAILABLE);
        return true;
    }
    return false;
}

///////////////////////////////////////////////////////////////////////////////

void __reset_i_queue_control(i_queue_control_t *control)
{
    control->tx_state.confirm_ns = 0;
    control->tx_state.last_ns = 0;
    control->tx_state.next_ns = 0;

    control->rx_state.next_nr = 0;
}

///////////////////////////////////////////////////////////////////////////////

void __i_queue_control_log_statistics(i_queue_control_t *control, uint8_t is_full)
{
    if (is_full)
    {
        LOG(TINY_LOG_WRN, "[%p] I_QUEUE is full N(S-free)queue=%d, N(S-awaiting confirm)confirm=%d, N(S-to send)next=%d\n", control,
            control->tx_state.last_ns, control->tx_state.confirm_ns, control->tx_state.next_ns);
    }
    else
    {
    LOG(TINY_LOG_INFO, "[%p] I_QUEUE is N(S)queue=%d, N(S)confirm=%d, N(S)next=%d\n", control,
            control->tx_state.last_ns, control->tx_state.confirm_ns, control->tx_state.next_ns);
    }
}

///////////////////////////////////////////////////////////////////////////////

uint8_t __i_queue_control_get_next_frame_to_receive(i_queue_control_t *control)
{
    return control->rx_state.next_nr;
}

///////////////////////////////////////////////////////////////////////////////

void __i_queue_control_move_to_next_frame_to_receive(i_queue_control_t *control)
{
    control->rx_state.next_nr = (control->rx_state.next_nr + 1) & seq_bits_mask;
}

///////////////////////////////////////////////////////////////////////////////
