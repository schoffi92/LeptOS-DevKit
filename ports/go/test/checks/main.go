// checks: the Go port's own checks (ports/go/test). Each prints "ok NAME"
// or "FAIL NAME: why"; the exit status is the number that failed.
//
//	checks [-child]    (-child: what the exec check runs)
package main

import (
	"bufio"
	"bytes"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"runtime"
	"runtime/debug"
	"sort"
	"strings"
	"sync"
	"sync/atomic"
	"syscall"
	"time"
)

var failed int

func check(name string, f func() error) {
	done := make(chan error, 1)
	go func() {
		defer func() {
			if r := recover(); r != nil {
				done <- fmt.Errorf("panic: %v", r)
			}
		}()
		done <- f()
	}()
	select {
	case err := <-done:
		if err != nil {
			failed++
			fmt.Printf("FAIL %s: %v\n", name, err)
		} else {
			fmt.Printf("ok %s\n", name)
		}
	case <-time.After(60 * time.Second):
		failed++
		fmt.Printf("FAIL %s: timed out\n", name)
	}
}

func main() {
	if len(os.Args) > 1 && os.Args[1] == "-child" {
		child()
		return
	}
	fmt.Printf("%s/%s %s, %d CPUs\n", runtime.GOOS, runtime.GOARCH, runtime.Version(), runtime.NumCPU())

	check("goroutines", func() error {
		var wg sync.WaitGroup
		var n atomic.Int64
		for i := 0; i < 2000; i++ {
			wg.Add(1)
			go func() {
				defer wg.Done()
				n.Add(1)
				runtime.Gosched()
			}()
		}
		wg.Wait()
		if n.Load() != 2000 {
			return fmt.Errorf("%d ran", n.Load())
		}
		return nil
	})

	check("channels", func() error {
		c := make(chan int)
		go func() {
			for i := 0; i < 100000; i++ {
				c <- i
			}
			close(c)
		}()
		sum := 0
		for v := range c {
			sum += v
		}
		if sum != 100000*99999/2 {
			return fmt.Errorf("sum %d", sum)
		}
		return nil
	})

	check("gc", func() error {
		var keep [][]byte
		for i := 0; i < 20000; i++ {
			b := make([]byte, 1<<(i%16))
			if i%100 == 0 {
				keep = append(keep, b)
			}
		}
		runtime.GC()
		big := make([]byte, 300<<20) // more than one 256 MiB mmap
		big[len(big)-1] = 1
		runtime.GC()
		debug.FreeOSMemory()
		var ms runtime.MemStats
		runtime.ReadMemStats(&ms)
		if ms.NumGC < 2 || len(keep) != 200 {
			return fmt.Errorf("NumGC %d", ms.NumGC)
		}
		return nil
	})

	check("timers", func() error {
		t0 := time.Now()
		time.Sleep(50 * time.Millisecond)
		d := time.Since(t0)
		if d < 50*time.Millisecond || d > 2*time.Second {
			return fmt.Errorf("slept %v", d)
		}
		tk := time.NewTicker(5 * time.Millisecond)
		for i := 0; i < 10; i++ {
			<-tk.C
		}
		tk.Stop()
		return nil
	})

	check("preemption", func() error {
		// A goroutine in a loop without calls: only a signal stops it.
		runtime.GOMAXPROCS(1)
		defer runtime.GOMAXPROCS(runtime.NumCPU())
		var stop atomic.Bool
		go func() {
			x := 0
			for !stop.Load() {
				x++
			}
		}()
		time.Sleep(10 * time.Millisecond)
		stop.Store(true)
		return nil
	})

	check("nil-dereference", func() (err error) {
		defer func() {
			r := recover()
			if re, ok := r.(runtime.Error); !ok || !strings.Contains(re.Error(), "nil pointer") {
				err = fmt.Errorf("recovered %v", r)
			}
		}()
		var p *[1 << 10]int
		p[5] = 1
		return errors.New("no fault")
	})

	check("divide-by-zero", func() (err error) {
		defer func() {
			r := recover()
			if re, ok := r.(runtime.Error); !ok || !strings.Contains(re.Error(), "divide by zero") {
				err = fmt.Errorf("recovered %v", r)
			}
		}()
		z := 0
		fmt.Sprint(10 / z)
		return errors.New("no fault")
	})

	check("deep-stack", func() error {
		var f func(int) int
		f = func(n int) int {
			var pad [64]byte
			pad[n%64] = byte(n)
			if n == 0 {
				return int(pad[0])
			}
			return f(n-1) + int(pad[n%64]&0)
		}
		f(200000)
		return nil
	})

	check("signal", func() error {
		c := make(chan os.Signal, 1)
		signal.Notify(c, syscall.SIGUSR1, syscall.SIGWINCH)
		defer signal.Stop(c)
		syscall.Kill(os.Getpid(), syscall.SIGWINCH)
		select {
		case s := <-c:
			if s != syscall.SIGWINCH {
				return fmt.Errorf("got %v", s)
			}
		case <-time.After(5 * time.Second):
			return errors.New("no signal")
		}
		return nil
	})

	check("files", func() error {
		dir, err := os.MkdirTemp("", "checks")
		if err != nil {
			return err
		}
		defer os.RemoveAll(dir)
		for i := 0; i < 5; i++ {
			if err := os.WriteFile(filepath.Join(dir, fmt.Sprint("f", i)), []byte(strings.Repeat("x", i*1000)), 0644); err != nil {
				return err
			}
		}
		if err := os.MkdirAll(filepath.Join(dir, "a", "b"), 0755); err != nil {
			return err
		}
		ents, err := os.ReadDir(dir)
		if err != nil {
			return err
		}
		var names []string
		for _, e := range ents {
			names = append(names, e.Name())
		}
		sort.Strings(names)
		if strings.Join(names, ",") != "a,f0,f1,f2,f3,f4" {
			return fmt.Errorf("ReadDir: %v", names)
		}
		fi, err := os.Stat(filepath.Join(dir, "f3"))
		if err != nil || fi.Size() != 3000 || fi.IsDir() {
			return fmt.Errorf("Stat: %v %v", fi, err)
		}
		if !ents[0].IsDir() {
			return fmt.Errorf("a is not a directory")
		}
		if err := os.Rename(filepath.Join(dir, "f1"), filepath.Join(dir, "a", "g")); err != nil {
			return err
		}
		if err := os.RemoveAll(filepath.Join(dir, "a")); err != nil {
			return err
		}
		if _, err := os.Stat(filepath.Join(dir, "a")); !os.IsNotExist(err) {
			return fmt.Errorf("RemoveAll left a: %v", err)
		}
		wd, err := os.Getwd()
		if err != nil || wd == "" {
			return fmt.Errorf("Getwd: %v", err)
		}
		return nil
	})

	check("exec", func() error {
		self, err := os.Executable()
		if err != nil {
			return err
		}
		cmd := exec.Command(self, "-child")
		cmd.Stdin = strings.NewReader("ping\n")
		cmd.Env = append(os.Environ(), "CHECKS_CHILD=1")
		out, err := cmd.Output()
		if err != nil {
			return fmt.Errorf("%v: %s", err, out)
		}
		if string(out) != "child got ping\n" {
			return fmt.Errorf("output %q", out)
		}
		err = exec.Command(self, "-child", "exit3").Run()
		var ee *exec.ExitError
		if !errors.As(err, &ee) || ee.ExitCode() != 3 {
			return fmt.Errorf("exit status: %v", err)
		}
		if _, err := exec.Command("/nonexistent/program").Output(); err == nil {
			return errors.New("ran a program that does not exist")
		}
		return nil
	})

	check("pipe", func() error {
		r, w, err := os.Pipe()
		if err != nil {
			return err
		}
		go func() {
			w.Write(bytes.Repeat([]byte("y"), 1<<20))
			w.Close()
		}()
		n, err := io.Copy(io.Discard, r)
		r.Close()
		if err != nil || n != 1<<20 {
			return fmt.Errorf("%d %v", n, err)
		}
		return nil
	})

	check("tcp", func() error {
		ln, err := net.Listen("tcp", "127.0.0.1:0")
		if err != nil {
			return err
		}
		defer ln.Close()
		go func() {
			for {
				c, err := ln.Accept()
				if err != nil {
					return
				}
				go func() {
					io.Copy(c, c)
					c.Close()
				}()
			}
		}()
		c, err := net.Dial("tcp", ln.Addr().String())
		if err != nil {
			return err
		}
		defer c.Close()
		msg := bytes.Repeat([]byte("hello "), 50000)
		go c.Write(msg)
		got := make([]byte, len(msg))
		c.SetReadDeadline(time.Now().Add(10 * time.Second))
		if _, err := io.ReadFull(c, got); err != nil {
			return err
		}
		if !bytes.Equal(got, msg) {
			return errors.New("echo differs")
		}
		c.SetReadDeadline(time.Now().Add(20 * time.Millisecond))
		if _, err := c.Read(got); !errors.Is(err, os.ErrDeadlineExceeded) {
			return fmt.Errorf("deadline: %v", err)
		}
		return nil
	})

	check("http", func() error {
		ln, err := net.Listen("tcp", "127.0.0.1:0")
		if err != nil {
			return err
		}
		srv := &http.Server{Handler: http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			fmt.Fprintf(w, "hello %s", r.URL.Path)
		})}
		go srv.Serve(ln)
		defer srv.Close()
		resp, err := http.Get("http://" + ln.Addr().String() + "/leptos")
		if err != nil {
			return err
		}
		b, _ := io.ReadAll(resp.Body)
		resp.Body.Close()
		if string(b) != "hello /leptos" {
			return fmt.Errorf("got %q", b)
		}
		return nil
	})

	check("threads", func() error {
		// Locked goroutines: each its own thread.
		var wg sync.WaitGroup
		for i := 0; i < 16; i++ {
			wg.Add(1)
			go func() {
				defer wg.Done()
				runtime.LockOSThread()
				defer runtime.UnlockOSThread()
				time.Sleep(10 * time.Millisecond)
			}()
		}
		wg.Wait()
		return nil
	})

	check("env-args", func() error {
		if os.Getenv("PATH") == "" {
			return errors.New("no PATH")
		}
		if len(os.Args) < 1 || !strings.Contains(os.Args[0], "/") && os.Args[0] == "" {
			return fmt.Errorf("args %q", os.Args)
		}
		host, err := os.Hostname()
		if err != nil || host == "" {
			return fmt.Errorf("Hostname: %q %v", host, err)
		}
		return nil
	})

	fmt.Printf("%d failed\n", failed)
	os.Exit(failed)
}

func child() {
	if len(os.Args) > 2 && os.Args[2] == "exit3" {
		os.Exit(3)
	}
	line, _ := bufio.NewReader(os.Stdin).ReadString('\n')
	if os.Getenv("CHECKS_CHILD") != "1" {
		fmt.Println("no environment")
		os.Exit(1)
	}
	fmt.Printf("child got %s", line)
}
