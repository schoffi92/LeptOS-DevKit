// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

//go:build !leptoshost

package syscall

func setTimespec(sec, nsec int64) Timespec {
	return Timespec{Sec: sec, Nsec: nsec}
}

func setTimeval(sec, usec int64) Timeval {
	return Timeval{Sec: sec, Usec: usec}
}

func (iov *Iovec) SetLen(length int) {
	iov.Len = uint64(length)
}

func (msghdr *Msghdr) SetControllen(length int) {
	msghdr.Controllen = uint32(length)
}

func (cmsg *Cmsghdr) SetLen(length int) {
	cmsg.Len = uint64(length)
}

// LeptOS's <sys/resource.h> has getrusage only.
const (
	RLIMIT_CPU    = 0
	RLIMIT_FSIZE  = 1
	RLIMIT_DATA   = 2
	RLIMIT_STACK  = 3
	RLIMIT_CORE   = 4
	RLIMIT_NOFILE = 7
	RLIMIT_AS     = 9
)

// Socket options LeptOS's <netinet/in.h> does not name (it has IP_TOS and
// IP_TTL), with Linux's values, so that package net builds: setting them
// fails with ENOPROTOOPT, which net does not need to succeed (no
// multicast, and an AF_INET6 socket is what LeptOS makes it).
const (
	SOCK_SEQPACKET = 0x5

	IP_MULTICAST_IF    = 0x20
	IP_MULTICAST_TTL   = 0x21
	IP_MULTICAST_LOOP  = 0x22
	IP_ADD_MEMBERSHIP  = 0x23
	IP_DROP_MEMBERSHIP = 0x24

	IPV6_UNICAST_HOPS   = 0x10
	IPV6_MULTICAST_IF   = 0x11
	IPV6_MULTICAST_HOPS = 0x12
	IPV6_MULTICAST_LOOP = 0x13
	IPV6_JOIN_GROUP     = 0x14
	IPV6_LEAVE_GROUP    = 0x15
	IPV6_V6ONLY         = 0x1a
)
