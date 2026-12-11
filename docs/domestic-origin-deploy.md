# KuroCat 官网（kurocat.cc）国内源站部署与回滚方案

> **当前状态**：本方案与静态部署包已在隔离工作区备好供审查，**尚未改动线上 DNS、证书或北京服务器生产配置**。请务必在操作前逐项核对服务器现有配置并完成备份。

---

## 一、已确认的线上基线（2026-12-11）

- **备案信息**：网站名称「黑猫桌面小站」，域名 `kurocat.cc`，ICP 管局审核通过，备案号 `京ICP备2025127017号-4`（页面页脚已加入并链接至 `https://beian.miit.gov.cn/`）。
- **当前线上托管（生产真实状态）**：
  - 权威 NS：`achiel.ns.cloudflare.com` / `zariyah.ns.cloudflare.com`（阿里云云解析 DNS 当前未接入，阿里云旧 GitHub Pages 记录均不生效，**不可**据此覆盖或迁移）。
  - Cloudflare 现有 4 条生效 DNS 记录：
    1. `@`（`kurocat.cc`）：`CNAME kurocat.pages.dev`（Proxied）
    2. `www`（`www.kurocat.cc`）：`CNAME kurocat.pages.dev`（Proxied）
    3. `workshop`（`workshop.kurocat.cc`）：`CNAME kurocat-workshop.pages.dev`（Proxied）—— 独立仓库 `chanke17/KuroCat-Workshop`，本次**不得**误改
    4. `@`（`kurocat.cc`）：Google Search Console 验证 `TXT` —— **必须**完整保留
  - 说明：仓库中虽仍保留 `.github/workflows/pages.yml` 与 `homepage/CNAME`，但线上实际源站为 **Cloudflare Pages（`kurocat.pages.dev`）**。
- **目标国内服务器**：
  - 实例 ID：`ddbc24e95758438b9d8e2f684c054a85`（阿里云北京轻量应用服务器，Alibaba Cloud Linux 4，2 vCPU / 2 GiB，公网 IP `60.205.218.61`，到期 2027-05-26，已装命令助手）。
  - 已知实机状态（命令助手已确认）：现有 Nginx 处于 `active` 状态，监听 **`80` / `8080` / `8081`**（**绝不可覆盖或影响 `8080` / `8081` 站点及现有 `default_server`**），无 `443` 监听；服务器具备 `python3` / `curl` / `openssl`，**未预装** `certbot` 或 `acme.sh`；此前外部探测 `HTTP + Host: kurocat.cc` 返回 `nginx/1.30.7`、`200`、`Content-Length: 896`。

---

## 二、静态产物生成来源与打包

1. **源码构建（如修改了 `scripts/homepage/` 下的模板或文案）**：
   ```bash
   python3 scripts/homepage/build.py
   ```
   - 同步生成 `homepage/index.html`、`homepage/en/index.html` 与中文字体子集 `homepage/assets/fonts/zcool-kuaile-subset.woff2`。
   - 官网所有渲染资源（CSS、自托管 WOFF2 字体、桌宠 JS/JSON、皮肤 WebP、Favicon、OG 图）全部自托管在 `homepage/` 内，无第三方 CDN 阻塞依赖；`site.js` 中唯一异步外部请求 `api.github.com`（Star 徽章）已增加 3.5 秒超时中止，避免国内网络长挂起。
2. **生成国内源站部署包（排除仅用于 GitHub Pages 的 `CNAME`）**：
   ```bash
   bash scripts/homepage/pack-domestic.sh 20261211
   ```
   - 产物：`dist/kurocat-homepage-domestic-20261211.tar.gz` 与对应 `.sha256` 校验文件。
   - 包含完整站点目录：`/`、`en/`、`obs-guide/`、`assets/`、`pet/`、`site.css`、`legacy.css`、`site.js`、`404.html`、`robots.txt`、`sitemap.xml`、`llms.txt`、`llms-full.txt`、`favicon.ico` 及 IndexNow 校验文件 `adfc0a118a8071782d6de9e7ec8e4d8b.txt`。

---

## 三、北京服务器部署步骤（不覆盖现有默认目录）

### 步骤 1：只读盘点与原配置备份（必做）

登录北京服务器（或通过命令助手执行），**先确认现有 Nginx 配置与端口占用，绝不假设 `/usr/share/nginx/html` 或默认配置可被覆盖**：

```bash
# 1. 查看当前 Nginx 完整生效配置、加载目录与监听端口
nginx -v
nginx -T
ss -tlnp | grep -E ':80|:443'
ls -la /etc/nginx/ /etc/nginx/conf.d/

# 2. 完整备份现有 /etc/nginx 配置与状态快照
BACKUP_DIR="/root/backup-kurocat-nginx-$(date +%Y%m%d-%H%M%S)"
mkdir -p "${BACKUP_DIR}"
cp -a /etc/nginx "${BACKUP_DIR}/etc-nginx"
nginx -T > "${BACKUP_DIR}/nginx-T.snapshot.conf" 2>&1 || true
echo "Backup saved at: ${BACKUP_DIR}"
```

确认：
- `/etc/nginx/nginx.conf` 中包含 `include /etc/nginx/conf.d/*.conf;`（如使用的是 `sites-enabled`，按实际目录放置配置）。
- 阿里云轻量防火墙（安全组）已放行 TCP `80` 和 `443` 入方向流量。

### 步骤 2：上传并解压到隔离的版本化目录

使用独立目录 `/srv/kurocat-site/releases/<release-id>` 与符号链接 `/srv/kurocat-site/current`，避免覆盖服务器原有 Web 目录，并支持秒级原子回滚：

```bash
RELEASE_ID="20261211"
sudo mkdir -p "/srv/kurocat-site/releases/${RELEASE_ID}" /var/www/acme-challenge

# 将本地 dist/kurocat-homepage-domestic-20261211.tar.gz 与 .sha256 上传至 /tmp/ 后校验并解压：
cd /tmp
sha256sum -c kurocat-homepage-domestic-20261211.tar.gz.sha256

sudo tar -xzf /tmp/kurocat-homepage-domestic-20261211.tar.gz \
  -C "/srv/kurocat-site/releases/${RELEASE_ID}"
sudo chown -R root:root "/srv/kurocat-site/releases/${RELEASE_ID}"
sudo chmod -R a+rX "/srv/kurocat-site/releases/${RELEASE_ID}"
sudo ln -sfn "/srv/kurocat-site/releases/${RELEASE_ID}" /srv/kurocat-site/current
```

### 步骤 3：阶段 A（HTTP 引导验证，不改动 `default_server`）

安装最小 HTTP 引导配置 [`deploy/nginx/kurocat.cc.http-bootstrap.conf`](../deploy/nginx/kurocat.cc.http-bootstrap.conf)：

```bash
sudo cp kurocat.cc.http-bootstrap.conf /etc/nginx/conf.d/kurocat.cc.conf
sudo nginx -t && sudo systemctl reload nginx

# 本机或远程通过 Host 头预验证（此时线上 DNS 尚未切换，零影响）：
curl -sS -I --resolve kurocat.cc:80:60.205.218.61 http://kurocat.cc/
curl -sS -I --resolve kurocat.cc:80:60.205.218.61 http://kurocat.cc/en/
curl -sS -I --resolve kurocat.cc:80:60.205.218.61 http://kurocat.cc/obs-guide/
curl -sS -I --resolve kurocat.cc:80:60.205.218.61 http://kurocat.cc/sitemap.xml
curl -sS -I --resolve kurocat.cc:80:60.205.218.61 http://kurocat.cc/vendor/three/   # 应返回 404
curl -sS -I --resolve www.kurocat.cc:80:60.205.218.61 http://www.kurocat.cc/      # 应返回 301 -> http://kurocat.cc/
curl -sS --resolve kurocat.cc:80:60.205.218.61 http://kurocat.cc/ | grep "京ICP备2025127017号-4"
```

### 步骤 4：签发受信任 CA 的免费 HTTPS 证书（服务器本地生成私钥，严禁自签名）

> 已知北京服务器仅有 `python3` / `curl` / `openssl`，无 `certbot` / `acme.sh`，且通过阿里云命令助手执行非交互命令。本仓库已提供零第三方依赖的 Python 3 + OpenSSL ACME v2 客户端 [`deploy/tls/issue-letsencrypt-acme.py`](../deploy/tls/issue-letsencrypt-acme.py)，**私钥直接在服务器本地生成（`chmod 600`）且绝不离开服务器**，原生支持**两步非交互 DNS-01**（切流前即可拿到真证书并验通 443）与**一步自动 HTTP-01 续期**。

证书覆盖 **`kurocat.cc` 与 `www.kurocat.cc`**，统一落盘于 `/etc/nginx/ssl/kurocat.cc/fullchain.pem`（`0644`）与 `/etc/nginx/ssl/kurocat.cc/privkey.pem`（`0600`）：

- **方式 A（首选，免费、无需装包、零停机预签）：仓库内置零依赖 ACME 客户端 + 两步 DNS-01**
  1. 上传 `deploy/tls/issue-letsencrypt-acme.py` 到 `/srv/kurocat-site/tls/issue-letsencrypt-acme.py`：
     ```bash
     sudo mkdir -p /srv/kurocat-site/tls /etc/nginx/ssl/kurocat.cc /var/lib/kurocat-acme
     sudo chmod 700 /etc/nginx/ssl/kurocat.cc /var/lib/kurocat-acme
     # 上传 issue-letsencrypt-acme.py 至 /srv/kurocat-site/tls/ 后执行第 1 步（先可加 --staging 演练）：
     sudo python3 /srv/kurocat-site/tls/issue-letsencrypt-acme.py \
       --mode dns-prepare \
       --domains kurocat.cc,www.kurocat.cc \
       --email <管理员邮箱>
     ```
     - 脚本会在本机自动生成 `account.key`（RSA-4096）与 `privkey.pem`（RSA-2048，留在服务器不外传），保存挂起订单至 `/var/lib/kurocat-acme/pending-order.json`，并打印两条 TXT 记录值。
  2. 在 Cloudflare DNS 添加两条临时 `TXT` 记录（TTL 选 Auto / 1 min）：
     - 名称 `_acme-challenge`（对应 `_acme-challenge.kurocat.cc`）= 脚本输出值 1
     - 名称 `_acme-challenge.www`（对应 `_acme-challenge.www.kurocat.cc`）= 脚本输出值 2
  3. 等待约 30–60 秒确认 TXT 已生效（可用 `curl` 或 `dig` 核对），通过命令助手执行第 2 步完成签发并写入 `fullchain.pem`：
     ```bash
     sudo python3 /srv/kurocat-site/tls/issue-letsencrypt-acme.py --mode dns-complete
     ```
  4. 签发完成后，清理 Cloudflare 中的两条临时 `_acme-challenge*` TXT 记录（**切勿**误删 Google 验证 TXT）。
- **方式 B（切 DNS 后的全自动续期 / 或切 DNS 后直接签发）：同一脚本 HTTP-01 模式**
  - 一旦 `kurocat.cc` 与 `www.kurocat.cc` 指向 `60.205.218.61`（DNS-only）且 Nginx 已放行 `/.well-known/acme-challenge/`（已在两份 Nginx 配置中内置，且不影响 `8080` / `8081` 站点），即可无须手工 TXT、一键签发与定时续期：
    ```bash
    sudo python3 /srv/kurocat-site/tls/issue-letsencrypt-acme.py \
      --mode http-webroot \
      --domains kurocat.cc,www.kurocat.cc \
      --email <管理员邮箱> \
      --webroot /var/www/acme-challenge \
      --min-days 30 \
      --reload-cmd "systemctl reload nginx"
    ```
  - 上线后将该命令加入 root crontab（如每周执行一次），证书剩余 `< 30` 天自动续期并平滑重载 Nginx。
- **方式 C（备选：阿里云免费 DV 证书，同样本机保留私钥）**：
  - 若不想走 ACME，可在服务器本机先生成私钥与 CSR（`openssl req -newkey rsa:2048 -nodes -keyout /etc/nginx/ssl/kurocat.cc/privkey.pem -out /tmp/kurocat.csr -subj "/CN=kurocat.cc" -addext "subjectAltName=DNS:kurocat.cc,DNS:www.kurocat.cc"`），将 CSR 提交至阿里云数字证书管理服务签发受信任 CA DV 证书，再下载 `fullchain.pem` 放回服务器（注意 90 天证书需人工定期续期，优先推荐方式 A+B 自动续期）。

### 步骤 5：阶段 B（启用正式 HTTPS Nginx 配置并切前验证）

确认证书文件存在且权限安全后，切换为正式配置 [`deploy/nginx/kurocat.cc.conf`](../deploy/nginx/kurocat.cc.conf)：

```bash
sudo cp kurocat.cc.conf /etc/nginx/conf.d/kurocat.cc.conf
sudo nginx -t && sudo systemctl reload nginx

# 切 DNS 前直接验证 443 端口真实证书与全部路由：
curl -sS -I --resolve kurocat.cc:443:60.205.218.61 https://kurocat.cc/
curl -sS -I --resolve www.kurocat.cc:443:60.205.218.61 https://www.kurocat.cc/    # 应为 301 -> https://kurocat.cc/
curl -sS -I --resolve kurocat.cc:443:60.205.218.61 https://kurocat.cc/en/
curl -sS -I --resolve kurocat.cc:443:60.205.218.61 https://kurocat.cc/obs-guide/
curl -sS -I --resolve kurocat.cc:443:60.205.218.61 https://kurocat.cc/sitemap.xml # 应为 200 application/xml
curl -sS -I --resolve kurocat.cc:443:60.205.218.61 https://kurocat.cc/robots.txt
curl -sS -I --resolve kurocat.cc:443:60.205.218.61 https://kurocat.cc/vendor/three/ # 应为 404 + no-store
```

---

## 四、域名仍在 Cloudflare 下的接入方案与成本对比

当前 `kurocat.cc` 权威 NS 在 Cloudflare，且线上 4 条记录指向 `kurocat.pages.dev`（根域 + `www`）和 `kurocat-workshop.pages.dev`（`workshop`）。将官网切至北京源站有以下三条可行路径：

| 方案 | 做法 | 额外成本 | 优点 | 风险与注意事项 |
| :--- | :--- | :--- | :--- | :--- |
| **方案 1（推荐起步）：保留 Cloudflare 权威 NS，仅把 `@` 和 `www` 改为 DNS-only（灰云）A 记录指向 `60.205.218.61`** | 先在 Cloudflare Pages 项目中确认/解除 `kurocat.cc` 与 `www.kurocat.cc` 绑定（避免托管 CNAME 冲突），再将两条 CNAME 改为 `A 60.205.218.61`（**关闭橙云代理 / DNS only**）；`workshop` CNAME 和 Google 验证 `TXT` 保持不动。 | **¥0**（Cloudflare Free 免费） | 改动面最小、零 NS 迁移风险、秒级回滚、`workshop.kurocat.cc` 零影响；国内直连北京服务器无 Cloudflare 代理绕路或 TLS 重置；Googlebot 也能直连抓取不受 Cloudflare 代理拦截。 | 必须关闭橙云代理（否则流量仍走 Cloudflare 海外节点）；海外访问直连北京延迟略增（静态 HTML 约 150–250ms，可接受）。 |
| **方案 2：将权威 NS 从 Cloudflare 迁至阿里云云解析 DNS，按境内/境外线路分流** | 先完整导出 Cloudflare 全部 4 条生效记录（含 `workshop` 与 Google `TXT`），清空阿里云里陈旧的 GitHub Pages 记录并写入正确记录，再在域名注册商修改 NS；境内线路 `@`/`www` 指向 `60.205.218.61`，境外线路可指向 `kurocat.pages.dev` 或同样指向 `60.205.218.61`。 | **¥0**（阿里云云解析免费版支持基础境内/境外分线路；仅需更细运营商线路或 SLA 时才需付费版） | 境内直连北京，境外可选走 Cloudflare Pages 边缘节点（延迟更低）。 | NS 切换有全球 TTL 传播窗口；若境内/境外分双源站，**每次发版必须两边同步更新**，否则易出现中海外内容不一致；迁移前严禁沿用阿里云现有旧记录。 |
| **方案 3：在北京源站前叠加国内 CDN（阿里云 CDN / DCDN / ESA）** | 保留 `60.205.218.61` 为源站，接入已备案域名至国内 CDN 加速分发。 | **按流量/资源包计费**（阿里云 CDN 国内流量按量约 ¥0.24/GB 起，或购买流量包；Cloudflare China 仅企业版且昂贵） | 面向高并发或大图/下载分发时可进一步降低全国各省延迟并保护源站带宽。 | 当前官网静态总包仅约 7.9 MB（单页首屏仅数百 KB），且下载大文件已走 `kurocat-download.app.workbuddy.host`；轻量服务器自带月流量包，**起步阶段无需额外购买 CDN**，后续按实际流量决定。 |

> **关键提醒**：无论采用方案 1 还是方案 2，**切勿修改 `workshop.kurocat.cc -> kurocat-workshop.pages.dev`** 与 **根域 Google Search Console 验证 `TXT`**；在切换为北京源站后，应尽快到 Google Search Console 对 `https://kurocat.cc/sitemap.xml` 重新提交/验证抓取状态，并检查 `www.kurocat.cc` 301 重定向生效情况。

---

## 五、回滚步骤

### 1. DNS 回滚到 Cloudflare Pages（若采用方案 1，分钟级恢复）
- 在 Cloudflare DNS 中将 `@` 与 `www` 改回 `CNAME kurocat.pages.dev`（Proxied），如曾解绑 Cloudflare Pages 自定义域则重新绑定 `kurocat.cc` 与 `www.kurocat.cc`（注意：上线稳定前**不要**启用 Nginx HSTS，避免回滚受阻）。

### 2. 北京服务器静态版本回滚（秒级）
```bash
sudo ln -sfn "/srv/kurocat-site/releases/<previous-release-id>" /srv/kurocat-site/current
```

### 3. 北京服务器 Nginx 配置完整回滚
```bash
# 移除新增的 kurocat.cc 站点配置，或从步骤 1 备份目录恢复整个 /etc/nginx
sudo rm -f /etc/nginx/conf.d/kurocat.cc.conf
# 如修改过其他原有文件，用备份还原：
# sudo cp -a "${BACKUP_DIR}/etc-nginx/." /etc/nginx/
sudo nginx -t && sudo systemctl reload nginx
```
