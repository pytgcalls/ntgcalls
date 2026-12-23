package main

import (
	"encoding/base64"
	"encoding/binary"
	"errors"
	"flag"
	"fmt"
	"log"
	"net"
	"os"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/amarnathcjd/gogram/telegram"
	"github.com/annihilatorrrr/gotgcall"
)

const (
	clockTicks   = 100
	idleSeconds  = 15
	joinInterval = 4 * time.Second
	settleTime   = 8 * time.Second
	startupWait  = 3 * time.Second
	leaveWait    = 2 * time.Second
	dialogLimit  = 100
	joinAttempts = 3
	retryWait    = 5 * time.Second
	portSize     = 2
	authKeySize  = 256
)

type sampler struct {
	pid int
}

func readStat(pid int) (ppid int, ticks uint64, err error) {
	data, err := os.ReadFile(fmt.Sprintf("/proc/%d/stat", pid))
	if err != nil {
		return 0, 0, err
	}
	fields := strings.Fields(string(data[strings.LastIndexByte(string(data), ')')+2:]))
	ppid, _ = strconv.Atoi(fields[1])
	user, _ := strconv.ParseUint(fields[11], 10, 64)
	system, _ := strconv.ParseUint(fields[12], 10, 64)
	return ppid, user + system, nil
}

func (s sampler) cpu() float64 {
	_, ticks, err := readStat(s.pid)
	if err != nil {
		log.Fatal(err)
	}
	return float64(ticks) / clockTicks
}

func (s sampler) children() []int {
	entries, _ := os.ReadDir("/proc")
	var pids []int
	for _, entry := range entries {
		pid, err := strconv.Atoi(entry.Name())
		if err != nil {
			continue
		}
		if ppid, _, err := readStat(pid); err == nil && ppid == s.pid {
			pids = append(pids, pid)
		}
	}
	return pids
}

func childrenCPU(pids []int) float64 {
	total := 0.0
	for _, pid := range pids {
		if _, ticks, err := readStat(pid); err == nil {
			total += float64(ticks) / clockTicks
		}
	}
	return total
}

func rss() uint64 {
	data, err := os.ReadFile("/proc/self/status")
	if err != nil {
		log.Fatal(err)
	}
	for _, line := range strings.Split(string(data), "\n") {
		if value, found := strings.CutPrefix(line, "VmRSS:"); found {
			kib, _ := strconv.ParseUint(strings.Fields(value)[0], 10, 64)
			return kib * 1024
		}
	}
	return 0
}

func (s sampler) sample(seconds int) (float64, uint64) {
	startCPU := s.cpu()
	start := time.Now()
	peak := uint64(0)
	for range seconds {
		time.Sleep(time.Second)
		peak = max(peak, rss())
	}
	return (s.cpu() - startCPU) / time.Since(start).Seconds() * 100, peak
}

func activeCall(tg *telegram.Client, chatID int64) (telegram.InputGroupCall, error) {
	peer, err := tg.ResolvePeer(chatID)
	if err != nil {
		return nil, err
	}
	channel, ok := peer.(*telegram.InputPeerChannel)
	if !ok {
		return nil, fmt.Errorf("chat %d is not a supergroup", chatID)
	}
	full, err := tg.ChannelsGetFullChannel(&telegram.InputChannelObj{
		ChannelID:  channel.ChannelID,
		AccessHash: channel.AccessHash,
	})
	if err != nil {
		return nil, err
	}
	info, ok := full.FullChat.(*telegram.ChannelFull)
	if !ok || info.Call == nil {
		return nil, fmt.Errorf("chat %d has no video chat", chatID)
	}
	return info.Call, nil
}

func join(tg *telegram.Client, me *telegram.UserObj, call telegram.InputGroupCall, params string) (string, error) {
	updates, err := tg.PhoneJoinGroupCall(&telegram.PhoneJoinGroupCallParams{
		Call:   call,
		JoinAs: &telegram.InputPeerUser{UserID: me.ID, AccessHash: me.AccessHash},
		Params: &telegram.DataJson{Data: params},
	})
	if err != nil {
		return "", err
	}
	if list, ok := updates.(*telegram.UpdatesObj); ok {
		for _, update := range list.Updates {
			if connection, ok := update.(*telegram.UpdateGroupCallConnection); ok && connection.Params != nil {
				return connection.Params.Data, nil
			}
		}
	}
	return "", errors.New("no UpdateGroupCallConnection in the join response")
}

func readSession() (*telegram.Session, error) {
	encoded := os.Getenv("TG_SESSION")
	if encoded == "" {
		return nil, errors.New("TG_SESSION is missing")
	}
	data, err := base64.URLEncoding.DecodeString(encoded[1:])
	if err != nil {
		return nil, errors.New("TG_SESSION is not a Telethon string session")
	}
	addressEnd := len(data) - authKeySize - portSize
	if addressEnd <= 1 {
		return nil, errors.New("TG_SESSION is too short")
	}
	address := net.IP(data[1:addressEnd]).String()
	port := binary.BigEndian.Uint16(data[addressEnd:])
	appID, err := strconv.Atoi(os.Getenv("TG_API_ID"))
	if err != nil {
		return nil, errors.New("TG_API_ID is missing or invalid")
	}
	return &telegram.Session{
		Key:      data[addressEnd+portSize:],
		Hostname: net.JoinHostPort(address, strconv.Itoa(int(port))),
		AppID:    int32(appID),
	}, nil
}

func connect() (*telegram.Client, error) {
	session, err := readSession()
	if err != nil {
		return nil, err
	}
	tg, err := telegram.NewClient(telegram.ClientConfig{
		AppID:         session.AppID,
		AppHash:       os.Getenv("TG_API_HASH"),
		StringSession: session.Encode(),
		MemorySession: true,
		Cache:         telegram.NewCache("", &telegram.CacheConfig{Memory: true, LogLevel: telegram.LogError}),
		LogLevel:      telegram.LogError,
	})
	if err != nil {
		return nil, err
	}
	return tg, tg.Connect()
}

func play(tg *telegram.Client, client *gotgcall.Client, me *telegram.UserObj, chat int64, source string) (telegram.InputGroupCall, error) {
	call, err := activeCall(tg, chat)
	if err != nil {
		return nil, err
	}
	params, err := client.CreateCall(chat)
	if err != nil {
		return nil, err
	}
	remote, err := join(tg, me, call, params)
	if err != nil {
		return nil, err
	}
	if err = client.Connect(chat, remote); err != nil {
		return call, err
	}
	return call, client.SetStreamSources(chat, gotgcall.FromFile(source, gotgcall.EncodeOptions{}))
}

func playWithRetries(tg *telegram.Client, client *gotgcall.Client, me *telegram.UserObj, chat int64, source string) (telegram.InputGroupCall, error) {
	for attempt := 1; ; attempt++ {
		call, err := play(tg, client, me, chat, source)
		if err == nil || attempt == joinAttempts {
			return call, err
		}
		log.Printf("join attempt %d in %d failed: %v", attempt, chat, err)
		_ = client.Stop(chat)
		time.Sleep(retryWait)
	}
}

func leave(tg *telegram.Client, client *gotgcall.Client, calls map[int64]telegram.InputGroupCall) {
	for chat, call := range calls {
		_ = client.Stop(chat)
		_, _ = tg.PhoneLeaveGroupCall(call, 0)
	}
	time.Sleep(leaveWait)
}

func run(source string, chats []int64, seconds int) error {
	tg, err := connect()
	if err != nil {
		return err
	}
	defer tg.Disconnect()
	me, err := tg.GetMe()
	if err != nil {
		return err
	}
	if _, err = tg.GetDialogs(&telegram.DialogOptions{Limit: dialogLimit, OffsetPeer: &telegram.InputPeerEmpty{}}); err != nil {
		return err
	}
	client, err := gotgcall.New()
	if err != nil {
		return err
	}
	defer client.Close()
	var states sync.Map
	client.OnConnectionChange(func(chat int64, info gotgcall.NetworkInfo) {
		states.Store(chat, info.State)
	})

	process := sampler{pid: os.Getpid()}
	time.Sleep(startupWait)
	baseCPU, baseRSS := process.sample(idleSeconds)

	calls := map[int64]telegram.InputGroupCall{}
	defer leave(tg, client, calls)
	for _, chat := range chats {
		call, err := playWithRetries(tg, client, me, chat, source)
		if call != nil {
			calls[chat] = call
		}
		if err != nil {
			return err
		}
		time.Sleep(joinInterval)
	}
	time.Sleep(settleTime)

	children := process.children()
	childrenStart := childrenCPU(children)
	start := time.Now()
	callCPU, callRSS := process.sample(seconds)
	ffmpegCPU := (childrenCPU(children) - childrenStart) / time.Since(start).Seconds() * 100
	connected := 0
	for _, chat := range chats {
		if state, ok := states.Load(chat); ok && state == gotgcall.Connected {
			connected++
		}
	}
	fmt.Printf(
		"calls=%d connected=%d cpu=%.2f%% ffmpeg_cpu=%.2f%% idle_cpu=%.2f%% rss_delta=%.1fMiB\n",
		len(chats), connected, callCPU, ffmpegCPU, baseCPU,
		float64(int64(callRSS)-int64(baseRSS))/1048576,
	)
	return nil
}

func main() {
	seconds := flag.Int("seconds", 40, "")
	flag.Parse()
	if flag.NArg() < 2 {
		log.Fatal("usage: gotgcall-bench [-seconds N] <source> <chat>...")
	}
	var chats []int64
	for _, arg := range flag.Args()[1:] {
		chat, err := strconv.ParseInt(arg, 10, 64)
		if err != nil {
			log.Fatal(err)
		}
		chats = append(chats, chat)
	}
	if err := run(flag.Arg(0), chats, *seconds); err != nil {
		log.Fatal(err)
	}
}
