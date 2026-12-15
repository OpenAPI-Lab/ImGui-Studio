package main

import (
	"bytes"
	"context"
	"crypto"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/binary"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/sigstore/sigstore/pkg/signature"
	"github.com/theupdateframework/go-tuf/v2/metadata"
)

func must[T any](t *testing.T, value T, err error) T {
	t.Helper()
	if err != nil {
		t.Fatal(err)
	}
	return value
}

func signer(t *testing.T) (*metadata.Key, signature.Signer) {
	t.Helper()
	pub, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	key, err := metadata.KeyFromPublicKey(pub)
	if err != nil {
		t.Fatal(err)
	}
	s, err := signature.LoadSigner(priv, crypto.Hash(0))
	if err != nil {
		t.Fatal(err)
	}
	return key, s
}

func signed[T metadata.Roles](t *testing.T, meta *metadata.Metadata[T], keys ...signature.Signer) []byte {
	t.Helper()
	for _, key := range keys {
		if _, err := meta.Sign(key); err != nil {
			t.Fatal(err)
		}
	}
	raw, err := meta.ToBytes(false)
	return must(t, raw, err)
}

type repository struct {
	server                                                                     *httptest.Server
	mu                                                                         sync.Mutex
	files                                                                      map[string][]byte
	root                                                                       []byte
	rootMeta                                                                   *metadata.Metadata[metadata.RootType]
	rootSigner, targetsSigner, snapshotSigner, timestampSigner, delegateSigner signature.Signer
	delegateKey                                                                *metadata.Key
	spec                                                                       request
	artifact                                                                   []byte
	identity                                                                   identity
	revoked, withPolicy                                                        bool
	transportMode, restrictedDigest                                            string
	advertisedLength                                                           int64
}

func newRepository(t *testing.T, name string) *repository {
	t.Helper()
	r := &repository{files: make(map[string][]byte)}
	rootKey, rootSigner := signer(t)
	targetsKey, targetsSigner := signer(t)
	snapshotKey, snapshotSigner := signer(t)
	timestampKey, timestampSigner := signer(t)
	r.delegateKey, r.delegateSigner = signer(t)
	r.rootSigner, r.targetsSigner, r.snapshotSigner, r.timestampSigner = rootSigner, targetsSigner, snapshotSigner, timestampSigner
	r.rootMeta = metadata.Root(time.Now().Add(time.Hour))
	for role, key := range map[string]*metadata.Key{
		metadata.ROOT: rootKey, metadata.TARGETS: targetsKey, metadata.SNAPSHOT: snapshotKey, metadata.TIMESTAMP: timestampKey,
	} {
		if err := r.rootMeta.Signed.AddKey(key, role); err != nil {
			t.Fatal(err)
		}
	}
	r.root = signed(t, r.rootMeta, rootSigner)
	rootFile := filepath.Join(t.TempDir(), "root.json")
	if err := os.WriteFile(rootFile, r.root, 0600); err != nil {
		t.Fatal(err)
	}
	r.server = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, req *http.Request) {
		r.mu.Lock()
		data, ok := r.files[req.URL.Path]
		mode := r.transportMode
		r.mu.Unlock()
		if ok {
			if strings.HasPrefix(req.URL.Path, "/targets/") {
				switch mode {
				case "cancel":
					_, _ = w.Write(data[:min(len(data), 128<<10)])
					w.(http.Flusher).Flush()
					select {
					case <-req.Context().Done():
					case <-time.After(35 * time.Second):
					}
					return
				case "truncated":
					data = data[:len(data)-1]
				case "altered":
					data = bytes.Clone(data)
					data[len(data)-1] ^= 1
				case "excess":
					data = append(bytes.Clone(data), 1)
				}
			}
			_, _ = w.Write(data)
			return
		}
		http.NotFound(w, req)
	}))
	t.Cleanup(r.server.Close)
	raw, err := os.ReadFile("../../tests/fixtures/isep/G1.isep")
	r.artifact = must(t, raw, err)
	r.spec = request{name, r.server.URL, sha(r.root), rootFile, t.TempDir(), "", "", "stable"}
	r.setArtifact(t, raw)
	return r
}

func (r *repository) setArtifact(t *testing.T, raw []byte) {
	t.Helper()
	r.artifact = raw
	start, size := binary.LittleEndian.Uint64(raw[32:40]), binary.LittleEndian.Uint64(raw[40:48])
	body := raw[start : start+size]
	var m struct {
		Publisher   struct{ ID string }
		ID, Version string
	}
	if err := json.Unmarshal(body, &m); err != nil {
		t.Fatal(err)
	}
	r.spec.Path, r.spec.PublisherID = m.Publisher.ID+"/reverse.isep", m.Publisher.ID
	r.identity = identity{m.Publisher.ID, m.ID, m.Version, sha(body), "stable"}
}

func (r *repository) publish(t *testing.T, version int64, exp time.Time, listed bool) {
	t.Helper()
	r.mu.Lock()
	defer r.mu.Unlock()
	top, delegated := metadata.Targets(exp), metadata.Targets(exp)
	top.Signed.Version, delegated.Signed.Version = version, version
	keyID, err := r.delegateKey.ID()
	must(t, keyID, err)
	top.Signed.Delegations = &metadata.Delegations{
		Keys:  map[string]*metadata.Key{keyID: r.delegateKey},
		Roles: []metadata.DelegatedRole{{Name: "editor", KeyIDs: []string{keyID}, Threshold: 1, Terminating: true, Paths: []string{r.spec.PublisherID + "/*"}}},
	}
	if listed {
		info, err := metadata.TargetFile().FromBytes(r.spec.Path, r.artifact, "sha256")
		must(t, info, err)
		if r.advertisedLength != 0 {
			info.Length = r.advertisedLength
		}
		custom, err := json.Marshal(r.identity)
		data := json.RawMessage(must(t, custom, err))
		info.Custom = &data
		delegated.Signed.Targets[r.spec.Path] = info
	}
	if r.revoked || r.withPolicy {
		path := r.spec.PublisherID + "/revocations.json"
		info, err := metadata.TargetFile().FromBytes(path, []byte("{}"), "sha256")
		must(t, info, err)
		entries := []restriction{}
		if r.revoked {
			digest := r.restrictedDigest
			if digest == "" {
				digest = r.identity.ManifestSHA256
			}
			entries = append(entries, restriction{digest, "test security hold"})
		}
		encoded, err := json.Marshal(revocations{r.spec.PublisherID, r.spec.Channel, 1, entries})
		data := json.RawMessage(must(t, encoded, err))
		info.Custom = &data
		delegated.Signed.Targets[path] = info
	}
	r.files[fmt.Sprintf("/%d.targets.json", version)] = signed(t, top, r.targetsSigner)
	r.files[fmt.Sprintf("/%d.editor.json", version)] = signed(t, delegated, r.delegateSigner)
	snapshot := metadata.Snapshot(exp)
	snapshot.Signed.Version = version
	snapshot.Signed.Meta = map[string]*metadata.MetaFiles{"targets.json": metadata.MetaFile(version), "editor.json": metadata.MetaFile(version)}
	r.files[fmt.Sprintf("/%d.snapshot.json", version)] = signed(t, snapshot, r.snapshotSigner)
	timestamp := metadata.Timestamp(exp)
	timestamp.Signed.Version = version
	timestamp.Signed.Meta = map[string]*metadata.MetaFiles{"snapshot.json": metadata.MetaFile(version)}
	r.files["/timestamp.json"] = signed(t, timestamp, r.timestampSigner)
}

func TestIndependentSourcesAndCachedRollback(t *testing.T) {
	official, external := newRepository(t, "official-test"), newRepository(t, "external-test")
	expires := time.Now().Add(time.Hour)
	official.publish(t, 2, expires, true)
	external.publish(t, 1, expires, true)
	for _, repo := range []*repository{official, external} {
		got, err := resolve(context.Background(), repo.spec)
		if err != nil {
			t.Fatal(err)
		}
		if got.Origin != repo.spec.Origin || got.SHA256 != sha(repo.artifact) || got.identity != repo.identity {
			t.Fatalf("unexpected target: %+v", got)
		}
	}
	mixed := external.spec
	mixed.RootFile, mixed.RootSHA256 = official.spec.RootFile, official.spec.RootSHA256
	if _, err := resolve(context.Background(), mixed); err == nil {
		t.Fatal("cross-source root accepted")
	}
	official.publish(t, 1, expires, true)
	if _, err := resolve(context.Background(), official.spec); err == nil {
		t.Fatal("timestamp rollback accepted")
	}
	official.publish(t, 3, time.Now().Add(-time.Minute), true)
	if _, err := resolve(context.Background(), official.spec); err == nil {
		t.Fatal("expired timestamp accepted")
	}
	official.publish(t, 4, expires, false)
	if _, err := resolve(context.Background(), official.spec); err == nil {
		t.Fatal("withdrawn target still listed")
	}
}

func TestCatalogLengths(t *testing.T) {
	repo := newRepository(t, "length-test")
	expires := time.Now().Add(time.Hour)
	for i, length := range []int64{1 << 30, 4 << 30, (4 << 30) + 1, 16 << 30, (16 << 30) + 1} {
		repo.advertisedLength = length
		repo.publish(t, int64(i)+1, expires, true)
		got, err := resolve(context.Background(), repo.spec)
		if length > 16<<30 {
			if err == nil {
				t.Fatal("target exceeded 16 GiB")
			}
		} else if err != nil || got.Length != length {
			t.Fatalf("length %d: target %d, error %v", length, got.Length, err)
		}
	}
}

func TestNativeStoreBridge(t *testing.T) {
	helper, store := os.Getenv("ISEP_TEST_HELPER"), os.Getenv("ISEP_TEST_STORE")
	if helper == "" || store == "" {
		t.Skip("set ISEP_TEST_HELPER and ISEP_TEST_STORE for the cross-language test")
	}
	repo := newRepository(t, "bridge-test")
	repo.publish(t, 1, time.Now().Add(time.Hour), true)
	repo.mu.Lock()
	repo.files["/packages/"+repo.spec.Path] = repo.artifact
	repo.mu.Unlock()
	data, err := json.Marshal(repo.spec)
	ctx, cancel := context.WithTimeout(context.Background(), 30*time.Second)
	defer cancel()
	command := exec.CommandContext(ctx, helper)
	command.Stdin = bytes.NewReader(must(t, data, err))
	receipt, err := command.Output()
	must(t, receipt, err)
	var resolved target
	if err := decode(receipt, &resolved); err != nil {
		t.Fatal(err)
	}

	// The test transport fetches exactly one staged package from loopback.
	client := &http.Client{Timeout: 3 * time.Second}
	response, err := client.Get(repo.server.URL + "/packages/" + resolved.Path)
	must(t, response, err)
	defer response.Body.Close()
	if response.StatusCode != http.StatusOK {
		t.Fatalf("package response %d", response.StatusCode)
	}
	payload, err := limited(response.Body, resolved.Length)
	must(t, payload, err)
	dir := t.TempDir()
	pkg, meta := filepath.Join(dir, "download.isep"), filepath.Join(dir, "receipt.json")
	if err := os.WriteFile(pkg, payload, 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(meta, receipt, 0600); err != nil {
		t.Fatal(err)
	}
	repo.revoked = true
	repo.publish(t, 2, time.Now().Add(time.Hour), true)
	policyRequest := repo.spec
	policyRequest.Path = repo.spec.PublisherID + "/revocations.json"
	data, err = json.Marshal(policyRequest)
	command = exec.CommandContext(ctx, helper)
	command.Stdin = bytes.NewReader(must(t, data, err))
	policy, err := command.Output()
	must(t, policy, err)
	policyPath := filepath.Join(dir, "policy.json")
	if err := os.WriteFile(policyPath, policy, 0600); err != nil {
		t.Fatal(err)
	}
	check := exec.CommandContext(ctx, store, "catalog-test", pkg, meta, policyPath)
	if runtime.GOOS != "windows" {
		check.Dir = dir
	}
	output, err := check.CombinedOutput()
	if err != nil {
		t.Fatalf("install: %v: %s", err, output)
	}
	t.Log(string(output))
	payload[len(payload)-1] ^= 1
	if err := os.WriteFile(pkg, payload, 0600); err != nil {
		t.Fatal(err)
	}
	check = exec.CommandContext(ctx, store, "catalog-test", pkg, meta)
	if runtime.GOOS != "windows" {
		check.Dir = dir
	}
	if output, err := check.CombinedOutput(); err == nil {
		t.Fatalf("package mismatch accepted: %s", output)
	}
}

func TestRotationAndBindings(t *testing.T) {
	repo := newRepository(t, "rotation-test")
	expires := time.Now().Add(time.Hour)
	repo.publish(t, 1, expires, true)
	_, err := resolve(context.Background(), repo.spec)
	if err != nil {
		t.Fatal(err)
	}
	key, next := signer(t)
	oldID := repo.rootMeta.Signed.Roles[metadata.ROOT].KeyIDs[0]
	if err := repo.rootMeta.Signed.RevokeKey(oldID, metadata.ROOT); err != nil {
		t.Fatal(err)
	}
	if err := repo.rootMeta.Signed.AddKey(key, metadata.ROOT); err != nil {
		t.Fatal(err)
	}
	repo.rootMeta.Signed.Version++
	repo.rootMeta.ClearSignatures()
	repo.files["/2.root.json"] = signed(t, repo.rootMeta, repo.rootSigner, next)
	repo.publish(t, 2, expires, true)
	_, err = resolve(context.Background(), repo.spec)
	if err != nil {
		t.Fatal(err)
	}
	repo.identity.Channel = "edge"
	repo.publish(t, 3, expires, true)
	if _, err := resolve(context.Background(), repo.spec); err == nil {
		t.Fatal("channel mismatch accepted")
	}
	bad := repo.spec
	bad.Path = bad.PublisherID + "/../reverse.isep"
	if _, err := resolve(context.Background(), bad); err == nil {
		t.Fatal("unsafe path accepted")
	}
	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	if _, err := resolve(ctx, repo.spec); err == nil {
		t.Fatal("cancelled operation resolved")
	}
}

func TestMarketplace(t *testing.T) {
	gui, artifact := os.Getenv("ISEP_TEST_MARKETPLACE"), os.Getenv("ISEP_TEST_NATIVE_ARTIFACT")
	if gui == "" || artifact == "" {
		t.Skip("set ISEP_TEST_MARKETPLACE and ISEP_TEST_NATIVE_ARTIFACT for the graphical test")
	}
	repo := newRepository(t, "marketplace-test")
	raw, err := os.ReadFile(artifact)
	repo.setArtifact(t, must(t, raw, err))
	repo.withPolicy = true
	repo.publish(t, 1, time.Now().Add(time.Hour), true)
	urlPath := func(contents []byte) string {
		return "/targets/" + repo.spec.PublisherID + "/" + sha(contents) + ".reverse.isep"
	}
	repo.mu.Lock()
	repo.files[urlPath(raw)] = raw
	repo.transportMode = os.Getenv("ISEP_TEST_TRANSPORT_MODE")
	repo.mu.Unlock()
	originalDigest := repo.identity.ManifestSHA256
	reloadEvent := os.Getenv("ISEP_TEST_RELOAD_EVENT")
	upgradePath := os.Getenv("ISEP_TEST_MARKETPLACE_UPDATE")
	var upgrade []byte
	if upgradePath != "" {
		next, err := os.ReadFile(upgradePath)
		upgrade = must(t, next, err)
		t.Logf("streamed source bytes: %d", len(raw))
	}
	dir, err := os.MkdirTemp(filepath.Dir(gui), "i6-")
	must(t, dir, err)
	t.Log("GUI test state:", dir)
	config, err := json.Marshal(repo.spec)
	must(t, config, err)
	configPath := filepath.Join(dir, "catalog.json")
	if err := os.WriteFile(configPath, config, 0600); err != nil {
		t.Fatal(err)
	}
	ready, published := filepath.Join(dir, "ready"), filepath.Join(dir, "published")
	ctx, cancel := context.WithTimeout(context.Background(), 50*time.Second)
	defer cancel()
	process := exec.CommandContext(ctx, gui, configPath, ready, published)
	process.Dir = filepath.Dir(gui)
	process.Env = append(os.Environ(), "IMGUI_STUDIO_STATE_DIR="+dir)
	var output bytes.Buffer
	process.Stdout, process.Stderr = &output, &output
	if err := process.Start(); err != nil {
		t.Fatal(err)
	}
	done := make(chan error, 1)
	go func() { done <- process.Wait() }()
	ticker := time.NewTicker(25 * time.Millisecond)
	defer ticker.Stop()
	issued, changed := false, false
	for {
		select {
		case err := <-done:
			t.Log(output.String())
			if err != nil {
				t.Fatal(err)
			}
			if reloadEvent != "" && !changed {
				t.Fatal("GUI exited before observing source change")
			}
			if !issued && repo.transportMode == "" {
				t.Fatal("GUI exited before an update or revocation was published")
			}
			return
		case <-ticker.C:
			if issued && !changed && reloadEvent != "" {
				if _, err := os.Stat(ready + ".observing"); err == nil {
					listed := true
					switch reloadEvent {
					case "candidate":
						repo.revoked = true
					case "old":
						repo.revoked, repo.restrictedDigest, listed = true, originalDigest, false
					case "target":
						repo.artifact = append(bytes.Clone(repo.artifact), 0)
					default:
						t.Fatal("unknown reload event")
					}
					repo.publish(t, 3, time.Now().Add(time.Hour), listed)
					changed = true
				}
			}
			if !issued {
				if _, err := os.Stat(ready); err == nil {
					if len(upgrade) == 0 {
						repo.revoked = true
					} else {
						repo.setArtifact(t, upgrade)
						repo.mu.Lock()
						repo.files[urlPath(upgrade)] = upgrade
						repo.mu.Unlock()
					}
					repo.publish(t, 2, time.Now().Add(time.Hour), true)
					if err := os.WriteFile(published, nil, 0600); err != nil {
						t.Fatal(err)
					}
					issued = true
				}
			}
		}
	}
}
