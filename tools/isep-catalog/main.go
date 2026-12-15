package main

import (
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"time"

	"github.com/theupdateframework/go-tuf/v2/metadata/config"
	"github.com/theupdateframework/go-tuf/v2/metadata/updater"
)

type request struct {
	Origin      string `json:"origin"`
	MetadataURL string `json:"metadataUrl"`
	RootSHA256  string `json:"rootSha256"`
	RootFile    string `json:"rootFile"`
	CacheDir    string `json:"cacheDir"`
	Path        string `json:"path"`
	PublisherID string `json:"publisherId"`
	Channel     string `json:"channel"`
}

type identity struct {
	PublisherID    string `json:"publisherId"`
	ID             string `json:"id"`
	Version        string `json:"version"`
	ManifestSHA256 string `json:"manifestSha256"`
	Channel        string `json:"channel"`
}

type restriction struct {
	Digest string `json:"digest"`
	Reason string `json:"reason"`
}
type revocations struct {
	PublisherID string        `json:"publisherId"`
	Channel     string        `json:"channel"`
	Schema      int           `json:"schema"`
	Entries     []restriction `json:"entries"`
}

type target struct {
	identity
	Origin       string       `json:"origin"`
	SourceID     string       `json:"sourceId"`
	DownloadURL  string       `json:"downloadUrl,omitempty"`
	Path         string       `json:"path"`
	Length       int64        `json:"length"`
	SHA256       string       `json:"sha256"`
	Restrictions *revocations `json:"restrictions,omitempty"`
}

var (
	atom        = regexp.MustCompile(`^[a-z0-9][a-z0-9_-]{0,95}$`)
	identifier  = regexp.MustCompile(`^[a-z0-9][a-z0-9._-]{0,127}$`)
	hashPattern = regexp.MustCompile(`^[0-9a-f]{64}$`)
)

func decode[T any](data []byte, out *T) error {
	reader := json.NewDecoder(bytes.NewReader(data))
	reader.DisallowUnknownFields()
	if err := reader.Decode(out); err != nil {
		return err
	}
	if reader.Decode(new(any)) != io.EOF {
		return errors.New("unexpected trailing JSON")
	}
	return nil
}

func validPath(name string) bool {
	if len(name) > 256 || !strings.HasSuffix(name, ".isep") {
		return false
	}
	for _, part := range strings.Split(name, "/") {
		if !identifier.MatchString(part) || strings.HasSuffix(part, ".") {
			return false
		}
	}
	return true
}

func limited(r io.Reader, max int64) ([]byte, error) {
	data, err := io.ReadAll(io.LimitReader(r, max+1))
	if err == nil && int64(len(data)) > max {
		err = errors.New("input exceeds byte limit")
	}
	return data, err
}

func sha(data []byte) string {
	sum := sha256.Sum256(data)
	return hex.EncodeToString(sum[:])
}

func resolve(ctx context.Context, spec request) (target, error) {
	var result target
	base, err := url.Parse(spec.MetadataURL)
	if err != nil || base.Host == "" || base.User != nil || base.RawQuery != "" ||
		base.Fragment != "" || base.RawPath != "" || base.Opaque != "" {
		return result, errors.New("invalid metadata URL")
	}
	ip := net.ParseIP(base.Hostname())
	loopback := ip != nil && ip.IsLoopback()
	if base.Scheme != "https" && !(base.Scheme == "http" && loopback) {
		return result, errors.New("TLS required outside loopback tests")
	}
	isPolicy := spec.Path == spec.PublisherID+"/revocations.json"
	if !atom.MatchString(spec.Origin) || !atom.MatchString(spec.PublisherID) ||
		!atom.MatchString(spec.Channel) || !hashPattern.MatchString(spec.RootSHA256) ||
		(!isPolicy && !validPath(spec.Path)) || !strings.HasPrefix(spec.Path, spec.PublisherID+"/") ||
		!filepath.IsAbs(spec.RootFile) || !filepath.IsAbs(spec.CacheDir) {
		return result, errors.New("invalid source, target or publisher binding")
	}

	root, err := os.Open(spec.RootFile)
	if err != nil {
		return result, err
	}
	defer root.Close()
	rootBytes, err := limited(root, 512000)
	if err != nil {
		return result, err
	}
	if sha(rootBytes) != spec.RootSHA256 {
		return result, errors.New("bootstrap root fingerprint mismatch")
	}

	binding, err := json.Marshal([]string{spec.Origin, base.String(), spec.RootSHA256})
	if err != nil {
		return result, err
	}
	result.SourceID = "tuf-" + sha(binding)
	cache := filepath.Join(spec.CacheDir, result.SourceID)
	if err := os.MkdirAll(cache, 0700); err != nil {
		return result, err
	}
	// The parent is private and supplied by the caller. A crash leaves a marker
	// requiring explicit recovery. Never discard the trusted metadata state.
	guard := filepath.Join(cache, "refresh.lock")
	if err := os.Mkdir(guard, 0700); err != nil {
		return result, fmt.Errorf("cannot lock source cache: %w", err)
	}
	defer os.Remove(guard)

	cfg, err := config.New(base.String(), rootBytes)
	if err != nil {
		return result, err
	}
	cfg.LocalMetadataDir = cache
	cfg.LocalTargetsDir = filepath.Join(cache, "unused-targets")
	cfg.MaxRootRotations = 16
	cfg.MaxDelegations = 16
	cfg.SnapshotMaxLength = 512000
	cfg.TargetsMaxLength = 512000
	transport := http.DefaultTransport.(*http.Transport).Clone()
	defer transport.CloseIdleConnections()
	transport.Proxy = nil
	client := &http.Client{
		Transport: transport,
		Timeout:   5 * time.Second,
		CheckRedirect: func(*http.Request, []*http.Request) error {
			return errors.New("catalog redirects are disabled")
		},
	}
	if err := cfg.SetDefaultFetcherHTTPClient(client); err != nil {
		return result, err
	}
	if err := cfg.SetDefaultFetcherRetry(100*time.Millisecond, 1); err != nil {
		return result, err
	}
	u, err := updater.NewContext(ctx, cfg)
	if err != nil {
		return result, err
	}
	if err := u.RefreshContext(ctx); err != nil {
		return result, err
	}
	info, err := u.GetTargetInfoContext(ctx, spec.Path)
	if err != nil {
		return result, err
	}
	if isPolicy {
		if info == nil || info.Custom == nil || len(*info.Custom) > 64<<10 {
			return result, errors.New("missing or oversized catalog restrictions")
		}
		var list revocations
		if err := decode(*info.Custom, &list); err != nil {
			return result, err
		}
		if list.Schema != 1 || list.PublisherID != spec.PublisherID || list.Channel != spec.Channel ||
			list.Entries == nil || len(list.Entries) > 256 {
			return result, errors.New("catalog restrictions do not match source policy")
		}
		for i, row := range list.Entries {
			if !hashPattern.MatchString(row.Digest) || len(row.Reason) == 0 || len(row.Reason) > 256 ||
				(i > 0 && list.Entries[i-1].Digest >= row.Digest) {
				return result, errors.New("invalid or duplicate catalog restriction")
			}
		}
		result.Origin, result.Path, result.Restrictions = spec.Origin, spec.Path, &list
		return result, nil
	}
	if info == nil || info.Custom == nil || info.Length < 192 || info.Length > 16<<30 {
		return result, errors.New("missing catalog target or unsupported artifact length")
	}
	sum := info.Hashes["sha256"]
	if len(sum) != sha256.Size {
		return result, errors.New("missing target SHA-256")
	}
	if err := decode(*info.Custom, &result.identity); err != nil {
		return result, err
	}
	if result.PublisherID != spec.PublisherID || result.Channel != spec.Channel ||
		!identifier.MatchString(result.ID) || len(result.Version) > 128 ||
		!hashPattern.MatchString(result.ManifestSHA256) {
		return result, errors.New("target publisher, channel or identity mismatch")
	}
	result.Origin, result.Path, result.Length = spec.Origin, spec.Path, info.Length
	result.SHA256 = hex.EncodeToString(sum)
	remotePath := spec.Path
	if u.GetTrustedMetadataSet().Root.Signed.ConsistentSnapshot && cfg.PrefixTargetsWithHash {
		split := strings.LastIndexByte(remotePath, '/') + 1
		remotePath = remotePath[:split] + result.SHA256 + "." + remotePath[split:]
	}
	result.DownloadURL, err = url.JoinPath(cfg.RemoteTargetsURL, remotePath)
	return result, err
}

func run() error {
	data, err := limited(os.Stdin, 16<<10)
	if err != nil {
		return err
	}
	var spec request
	if err := decode(data, &spec); err != nil {
		return err
	}
	ctx, cancel := context.WithTimeout(context.Background(), 20*time.Second)
	defer cancel()
	result, err := resolve(ctx, spec)
	if err != nil {
		return err
	}
	return json.NewEncoder(os.Stdout).Encode(result)
}

func main() {
	if err := run(); err != nil {
		message := err.Error()
		if len(message) > 512 {
			message = message[:512]
		}
		fmt.Fprintln(os.Stderr, message)
		os.Exit(1)
	}
}
