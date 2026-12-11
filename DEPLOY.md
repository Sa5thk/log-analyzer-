# Putting the project on GitHub and Vercel (beginner guide)

## What you are about to do

- **GitHub** = a website that stores your code (like Google Drive for programmers). Needed so Vercel can read your code.
- **Vercel** = a website that runs your project on the internet and gives you a public link.

Vercel cannot run a C++ program directly the way your laptop does. So this project includes:

```
Browser page  ->  api/analyze.js (small Node.js function)  ->  vendor/loganalyzer (your C++ program, precompiled for Linux)
(public/index.html)
```

You do **not** need to compile anything for Vercel. The Linux version of your program is already in `vendor/loganalyzer`.

> Limits of the free web demo: logs up to about 4 MB per request. For millions of lines, use the command-line version on your computer.

---

## PART A - Put the code on GitHub (no coding tools needed)

### A1. Create a GitHub account
1. Go to https://github.com and click **Sign up**.
2. Enter email, password, username. Verify your email.

### A2. Create an empty repository
1. After logging in, click the **+** icon (top right) -> **New repository**.
2. **Repository name:** `log-analyzer`
3. Choose **Public** (Vercel Hobby works with public repos; this also lets recruiters see it).
4. Do NOT tick "Add a README" (we already have one).
5. Click **Create repository**.

### A3. Upload the project
1. Unzip `log-analyzer-github-vercel.zip` on your computer. Open the folder until you see `src`, `include`, `api`, `public`, `vendor`, `README.md`, `vercel.json` and so on.
2. On your new empty GitHub page, click the link **uploading an existing file**.
3. Select **everything inside** the folder (Ctrl+A) and drag it into the browser window. (Drag the contents, not the outer folder, so `README.md` ends up at the top level.)
4. Wait until all files finish uploading.
5. Scroll down and click **Commit changes**.

### A4. Check it
On your repository page you should see these at the top level:
`.github`, `api`, `include`, `public`, `sample`, `scripts`, `src`, `tests`, `tools`, `vendor`, `.gitignore`, `CMakeLists.txt`, `DEPLOY.md`, `LICENSE`, `Makefile`, `README.md`, `package.json`, `vercel.json`.

**Important check:** open the `vendor` folder. You must see `loganalyzer` (about 2 MB). If it is missing, the web demo cannot work. Upload it again.

(If a folder like `.github` is missing, upload it separately: **Add file -> Upload files**.)

### Optional: using Git commands instead
Install Git from https://git-scm.com, then in the project folder:
```bash
git init
git add .
git commit -m "Log analyzer with Vercel web demo"
git branch -M main
git remote add origin https://github.com/YOUR-USERNAME/log-analyzer.git
git push -u origin main
```
(Replace `YOUR-USERNAME`. A browser window opens to log in.)

---

## PART B - Deploy on Vercel (free)

### B1. Create a Vercel account
1. Go to https://vercel.com and click **Sign Up**.
2. Choose the **Hobby** plan (free, for personal projects).
3. Click **Continue with GitHub** and allow access.

### B2. Import your repository
1. On the Vercel dashboard click **Add New... -> Project**.
2. Find `log-analyzer` in the list and click **Import**.
   (If it is not listed, click "Adjust GitHub App Permissions" and allow that repository.)

### B3. Settings screen
| Setting | Value |
|---|---|
| Framework Preset | **Other** |
| Root Directory | `./` (leave as is) |
| Build Command | leave empty / default |
| Output Directory | leave as is (`vercel.json` already sets `public`) |
| Install Command | leave default |

Click **Deploy**.

### B4. Wait and open
After about a minute you see **Congratulations!** Click the preview image or **Visit**. Your link looks like `https://log-analyzer-abc123.vercel.app`.

### B5. Test it
1. Click **Load sample log**.
2. Question: **Show matching lines**, Exact level: **ERROR**, Module name: `db`.
3. Click **Analyze**. You should see 4 lines, including "Deadlock detected".
4. Try "Most repeated messages" and "Find sudden bursts" too.

### B6. Updating later
Every time you change a file on GitHub, Vercel redeploys automatically within a minute.

### B7. Add the link to GitHub
Open `README.md` on GitHub -> pencil icon -> replace `<paste your Vercel URL here>` with your link -> **Commit changes**.

---

## Troubleshooting

| Problem | Likely cause and fix |
|---|---|
| Page says **404: NOT_FOUND** | Vercel -> your project -> Settings -> Build and Development Settings -> set **Output Directory** to `public`, then redeploy. |
| Analyze shows "Analyzer binary not found" | `vendor/loganalyzer` was not uploaded, or `vercel.json` is not at the top level of the repo. Re-upload, then redeploy. |
| Analyze shows `EACCES` or `Exec format error` | The binary was replaced by a Windows `.exe` or a Mac build. It must be a **Linux x86_64** binary. Restore the original, or rebuild with `scripts/build-vercel-binary.sh` inside WSL (Windows) or a GitHub Codespace. |
| "Log is too large" | The free request limit is about 4.5 MB. Use a smaller log, or the command-line version. |
| "no valid log entries found" | Your lines must look like `2026-12-11 10:00:00 [ERROR] [db] message`. |
| Something else | Vercel -> your project -> **Logs** tab shows the error message from the function. |

## Where this kind of tool is used
- Developers finding why an app crashed.
- Support / DevOps engineers investigating outages ("what broke at 3 AM?").
- Security teams scanning for suspicious bursts of failed logins.

Professional versions: Splunk, the ELK stack, Datadog, `grep`.

## What to say about it in an interview or on a CV
"Built a C++17 log analysis engine with an inverted index and time-sorted storage (25x faster than linear scan on 2M lines), plus a serverless web demo on Vercel running the compiled binary."
