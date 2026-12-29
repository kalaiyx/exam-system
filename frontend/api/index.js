const crypto = require("crypto");
const { Pool } = require("pg");

const EXAM_QUESTION_COUNT = 10;
const EXAM_TIME_SECONDS = 10 * 60;
const PASS_PERCENTAGE = 33.0;

class AppError extends Error {
  constructor(status, message) {
    super(message);
    this.status = status;
  }
}

let pool = null;
let initPromise = null;

function getConnectionString() {
  const direct =
    process.env.DATABASE_URL ||
    process.env.POSTGRES_URL ||
    process.env.POSTGRES_PRISMA_URL ||
    process.env.STORAGE_POSTGRES_URL ||
    process.env.STORAGE_POSTGRES_URL_NON_POOLING ||
    process.env.STORAGE_DATABASE_URL ||
    "";
  if (direct) return direct;

  // Support custom Vercel Storage connection prefixes (e.g. MYDB_POSTGRES_URL).
  for (const [key, value] of Object.entries(process.env)) {
    if (
      value &&
      (key.endsWith("_POSTGRES_URL") ||
        key.endsWith("_POSTGRES_URL_NON_POOLING") ||
        key.endsWith("_DATABASE_URL"))
    ) {
      return value;
    }
  }
  return "";
}

function getPool() {
  const rawConnectionString = getConnectionString();
  if (!rawConnectionString) {
    throw new AppError(
      500,
      "Database is not connected yet. Add DATABASE_URL (e.g. Neon or Supabase Postgres) in Vercel Project Settings → Environment Variables and redeploy."
    );
  }
  if (!pool) {
    let connectionString = rawConnectionString;
    const isLocal =
      rawConnectionString.includes("localhost") || rawConnectionString.includes("127.0.0.1");

    // Strip sslmode from the URL so pg respects ssl: { rejectUnauthorized: false }
    // (Supabase pooler URLs often include ?sslmode=require, which otherwise triggers
    // SELF_SIGNED_CERT_IN_CHAIN in node-postgres).
    try {
      const parsed = new URL(rawConnectionString);
      parsed.searchParams.delete("sslmode");
      parsed.searchParams.delete("supa");
      connectionString = parsed.toString();
    } catch {
      // Keep raw string if URL parsing fails
    }

    pool = new Pool({
      connectionString,
      ssl: isLocal ? false : { rejectUnauthorized: false },
      max: 5,
      connectionTimeoutMillis: 10000
    });
  }
  return pool;
}

const STARTER_QUESTIONS = [
  // GK (5)
  ["GK", "Which planet is known as the Red Planet?", "Venus", "Mars", "Jupiter", "Saturn", "B"],
  ["GK", "Who is known as the Father of the Indian Constitution?", "Mahatma Gandhi", "Jawaharlal Nehru", "Dr. B. R. Ambedkar", "Sardar Patel", "C"],
  ["GK", "What is the capital city of Japan?", "Seoul", "Beijing", "Tokyo", "Bangkok", "C"],
  ["GK", "Which gas do plants absorb from the atmosphere for photosynthesis?", "Oxygen", "Nitrogen", "Carbon Dioxide", "Hydrogen", "C"],
  ["GK", "Which is the largest ocean on Earth?", "Atlantic Ocean", "Indian Ocean", "Arctic Ocean", "Pacific Ocean", "D"],

  // Aptitude (5)
  ["Aptitude", "What is 25% of 200?", "25", "40", "50", "75", "C"],
  ["Aptitude", "A train travels 120 km in 2 hours. What is its average speed?", "40 km/h", "50 km/h", "60 km/h", "80 km/h", "C"],
  ["Aptitude", "Find the next number in the series: 2, 6, 12, 20, ?", "28", "30", "32", "36", "B"],
  ["Aptitude", "If 5 pens cost Rs. 75, what is the cost of 8 pens?", "Rs. 100", "Rs. 110", "Rs. 120", "Rs. 135", "C"],
  ["Aptitude", "What is the average of 10, 20, 30, 40, and 50?", "25", "30", "35", "40", "B"],

  // English (5)
  ["English", "Choose the synonym of 'Rapid'.", "Slow", "Quick", "Weak", "Silent", "B"],
  ["English", "Choose the antonym of 'Generous'.", "Kind", "Helpful", "Selfish", "Brave", "C"],
  ["English", "Fill in the blank: She ___ to college every morning.", "go", "goes", "going", "gone", "B"],
  ["English", "Which word is spelled correctly?", "Definately", "Definitely", "Definatly", "Defenetly", "B"],
  ["English", "Identify the verb in: 'The student solved the puzzle quickly.'", "student", "solved", "puzzle", "quickly", "B"],

  // Basic C++ (5)
  ["Basic C++", "Which header file is required to use std::cout in C++?", "<stdio.h>", "<iostream>", "<vector>", "<string>", "B"],
  ["Basic C++", "Which symbol is used to end most statements in C++?", ":", ".", ";", ",", "C"],
  ["Basic C++", "Which OOP concept allows a class to inherit properties from another class?", "Encapsulation", "Inheritance", "Abstraction", "Overloading", "B"],
  ["Basic C++", "Which STL container stores key-value pairs in sorted order by key?", "std::vector", "std::stack", "std::map", "std::queue", "C"],
  ["Basic C++", "Which keyword is used in C++ to handle exceptions?", "try and catch", "if and else", "switch and case", "for and while", "A"]
];

async function ensureSchema() {
  if (initPromise) return initPromise;
  initPromise = (async () => {
    const db = getPool();

    await db.query(`
      CREATE TABLE IF NOT EXISTS users (
        id SERIAL PRIMARY KEY,
        name TEXT NOT NULL,
        register_no TEXT NOT NULL UNIQUE,
        password_hash TEXT NOT NULL,
        salt TEXT NOT NULL,
        role TEXT NOT NULL CHECK (role IN ('student', 'admin'))
      );

      CREATE TABLE IF NOT EXISTS questions (
        id SERIAL PRIMARY KEY,
        subject TEXT NOT NULL,
        question TEXT NOT NULL,
        option_a TEXT NOT NULL,
        option_b TEXT NOT NULL,
        option_c TEXT NOT NULL,
        option_d TEXT NOT NULL,
        answer TEXT NOT NULL CHECK (answer IN ('A', 'B', 'C', 'D'))
      );

      CREATE TABLE IF NOT EXISTS attempts (
        id SERIAL PRIMARY KEY,
        user_id INTEGER NOT NULL REFERENCES users(id),
        start_time BIGINT NOT NULL,
        submit_time BIGINT,
        status TEXT NOT NULL CHECK (status IN ('in_progress', 'submitted'))
      );

      CREATE TABLE IF NOT EXISTS attempt_questions (
        id SERIAL PRIMARY KEY,
        attempt_id INTEGER NOT NULL REFERENCES attempts(id),
        question_id INTEGER NOT NULL REFERENCES questions(id) ON DELETE CASCADE,
        position INTEGER NOT NULL,
        UNIQUE (attempt_id, position),
        UNIQUE (attempt_id, question_id)
      );

      CREATE TABLE IF NOT EXISTS responses (
        id SERIAL PRIMARY KEY,
        attempt_id INTEGER NOT NULL REFERENCES attempts(id),
        question_id INTEGER NOT NULL REFERENCES questions(id) ON DELETE CASCADE,
        chosen_option TEXT,
        marked BOOLEAN NOT NULL DEFAULT FALSE,
        UNIQUE (attempt_id, question_id)
      );

      CREATE TABLE IF NOT EXISTS results (
        id SERIAL PRIMARY KEY,
        attempt_id INTEGER NOT NULL UNIQUE REFERENCES attempts(id),
        score INTEGER NOT NULL,
        total INTEGER NOT NULL,
        percentage DOUBLE PRECISION NOT NULL,
        correct INTEGER NOT NULL,
        wrong INTEGER NOT NULL,
        skipped INTEGER NOT NULL,
        status TEXT NOT NULL CHECK (status IN ('PASS', 'FAIL'))
      );

      CREATE TABLE IF NOT EXISTS sessions (
        token TEXT PRIMARY KEY,
        user_id INTEGER NOT NULL REFERENCES users(id),
        created_at BIGINT NOT NULL
      );
    `);

    // Seed default admin account if missing.
    const adminCheck = await db.query(
      "SELECT id FROM users WHERE register_no = $1 LIMIT 1",
      ["ADMIN001"]
    );
    if (adminCheck.rowCount === 0) {
      const salt = randomHex(16);
      const hash = hashPassword("Admin@123", salt);
      await db.query(
        "INSERT INTO users (name, register_no, password_hash, salt, role) VALUES ($1, $2, $3, $4, 'admin')",
        ["Administrator", "ADMIN001", hash, salt]
      );
    }

    // Seed 20 starter questions if table is empty.
    const qCount = await db.query("SELECT COUNT(*)::int AS count FROM questions");
    if (qCount.rows[0].count === 0) {
      for (const q of STARTER_QUESTIONS) {
        await db.query(
          `INSERT INTO questions (subject, question, option_a, option_b, option_c, option_d, answer)
           VALUES ($1, $2, $3, $4, $5, $6, $7)`,
          q
        );
      }
    }
  })().catch((err) => {
    initPromise = null;
    throw err;
  });

  return initPromise;
}

function nowSeconds() {
  return Math.floor(Date.now() / 1000);
}

function trim(value) {
  return typeof value === "string" ? value.trim() : "";
}

function toUpper(value) {
  return trim(value).toUpperCase();
}

function isValidOption(opt) {
  return opt === "A" || opt === "B" || opt === "C" || opt === "D";
}

function randomHex(byteCount) {
  return crypto.randomBytes(byteCount).toString("hex");
}

function hashPassword(password, salt) {
  return crypto.createHash("sha256").update(salt + password).digest("hex");
}

function homePageForRole(role) {
  return role === "admin" ? "/admin.html" : "/dashboard.html";
}

function sendJson(res, status, body) {
  res.statusCode = status;
  res.setHeader("Content-Type", "application/json; charset=utf-8");
  res.end(JSON.stringify(body));
}

function readJsonBody(req) {
  return new Promise((resolve, reject) => {
    if (req.body && typeof req.body === "object") {
      return resolve(req.body);
    }
    if (typeof req.body === "string") {
      if (!req.body.trim()) return reject(new AppError(400, "Request body is empty."));
      try {
        return resolve(JSON.parse(req.body));
      } catch {
        return reject(new AppError(400, "Invalid JSON format."));
      }
    }

    let raw = "";
    req.on("data", (chunk) => {
      raw += chunk;
      if (raw.length > 1024 * 1024) {
        req.destroy();
      }
    });
    req.on("end", () => {
      if (!raw.trim()) return reject(new AppError(400, "Request body is empty."));
      try {
        resolve(JSON.parse(raw));
      } catch {
        reject(new AppError(400, "Invalid JSON format."));
      }
    });
    req.on("error", () => reject(new AppError(400, "Could not read request body.")));
  });
}

function extractToken(req) {
  const auth = req.headers.authorization || "";
  if (auth.startsWith("Bearer ") && auth.length > 7) {
    return auth.slice(7).trim();
  }

  const cookie = req.headers.cookie || "";
  const match = cookie.match(/(?:^|;\s*)exam_token=([^;]+)/);
  if (match && match[1]) {
    return decodeURIComponent(match[1].trim());
  }
  return "";
}

async function requireAuth(req, db) {
  const token = extractToken(req);
  if (!token) {
    throw new AppError(401, "Please log in to continue.");
  }
  const result = await db.query(
    `SELECT u.id, u.name, u.register_no, u.role
     FROM sessions s
     JOIN users u ON u.id = s.user_id
     WHERE s.token = $1
     LIMIT 1`,
    [token]
  );
  if (result.rowCount === 0) {
    throw new AppError(401, "Your session expired. Please log in again.");
  }
  const row = result.rows[0];
  return {
    id: row.id,
    name: row.name,
    registerNo: row.register_no,
    role: row.role,
    homePage: homePageForRole(row.role)
  };
}

async function requireRole(req, db, role) {
  const user = await requireAuth(req, db);
  if (user.role !== role) {
    throw new AppError(403, "You do not have permission to access this resource.");
  }
  return user;
}

function questionToJsonPublic(q) {
  return {
    id: q.id,
    subject: q.subject,
    question: q.question,
    optionA: q.option_a,
    optionB: q.option_b,
    optionC: q.option_c,
    optionD: q.option_d
  };
}

function questionToJsonAdmin(q) {
  return {
    id: q.id,
    subject: q.subject,
    question: q.question,
    optionA: q.option_a,
    optionB: q.option_b,
    optionC: q.option_c,
    optionD: q.option_d,
    answer: q.answer
  };
}

function validateQuestionInput(body) {
  const q = {
    subject: trim(body.subject),
    question: trim(body.question),
    optionA: trim(body.optionA),
    optionB: trim(body.optionB),
    optionC: trim(body.optionC),
    optionD: trim(body.optionD),
    answer: toUpper(body.answer)
  };
  if (!q.subject || !q.question || !q.optionA || !q.optionB || !q.optionC || !q.optionD) {
    throw new AppError(400, "All question fields and options are required.");
  }
  if (!isValidOption(q.answer)) {
    throw new AppError(400, "Correct answer must be A, B, C, or D.");
  }
  return q;
}

function shuffleArray(list) {
  const copy = list.slice();
  for (let i = copy.length - 1; i > 0; i--) {
    const j = Math.floor(Math.random() * (i + 1));
    [copy[i], copy[j]] = [copy[j], copy[i]];
  }
  return copy;
}

function csvEscape(field) {
  const str = String(field ?? "");
  if (/[,"\r\n]/.test(str)) {
    return '"' + str.replace(/"/g, '""') + '"';
  }
  return str;
}

async function getAttemptQuestions(db, attemptId) {
  const res = await db.query(
    `SELECT q.id, q.subject, q.question, q.option_a, q.option_b, q.option_c, q.option_d, q.answer
     FROM attempt_questions aq
     JOIN questions q ON q.id = aq.question_id
     WHERE aq.attempt_id = $1
     ORDER BY aq.position ASC`,
    [attemptId]
  );
  return res.rows;
}

async function getSavedAnswersMap(db, attemptId) {
  const res = await db.query(
    `SELECT question_id, chosen_option, marked
     FROM responses
     WHERE attempt_id = $1`,
    [attemptId]
  );
  const map = {};
  for (const row of res.rows) {
    map[row.question_id] = {
      chosenOption: row.chosen_option || "",
      marked: Boolean(row.marked)
    };
  }
  return map;
}

function computeResult(questions, savedMap) {
  let correct = 0;
  let wrong = 0;
  let skipped = 0;

  for (const q of questions) {
    const saved = savedMap[q.id];
    const chosen = saved ? saved.chosenOption : "";
    if (!chosen) skipped += 1;
    else if (chosen === q.answer) correct += 1;
    else wrong += 1;
  }

  const score = correct;
  const total = correct + wrong + skipped;
  const percentage = total > 0 ? (score * 100.0) / total : 0.0;
  const status = percentage >= PASS_PERCENTAGE ? "PASS" : "FAIL";
  return { correct, wrong, skipped, score, total, percentage, status };
}

async function findResultRow(db, attemptId) {
  const res = await db.query(
    `SELECT r.id AS result_id, r.attempt_id, a.user_id, u.name, u.register_no,
            r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status,
            a.start_time, a.submit_time
     FROM results r
     JOIN attempts a ON a.id = r.attempt_id
     JOIN users u ON u.id = a.user_id
     WHERE r.attempt_id = $1
     LIMIT 1`,
    [attemptId]
  );
  return res.rowCount > 0 ? res.rows[0] : null;
}

async function finalizeAttempt(db, attempt, userId, now) {
  const questions = await getAttemptQuestions(db, attempt.id);
  const savedMap = await getSavedAnswersMap(db, attempt.id);
  const result = computeResult(questions, savedMap);

  let submitTime = Math.min(now, Number(attempt.start_time) + EXAM_TIME_SECONDS);
  if (submitTime < Number(attempt.start_time)) submitTime = Number(attempt.start_time);

  const client = await db.connect();
  try {
    await client.query("BEGIN");
    const check = await client.query(
      "SELECT user_id, status FROM attempts WHERE id = $1 FOR UPDATE",
      [attempt.id]
    );
    if (check.rowCount === 0) {
      throw new AppError(404, "Exam attempt not found.");
    }
    if (check.rows[0].user_id !== userId) {
      throw new AppError(403, "You cannot submit another student's exam.");
    }
    if (check.rows[0].status !== "in_progress") {
      throw new AppError(409, "This exam has already been submitted.");
    }

    await client.query(
      "UPDATE attempts SET status = 'submitted', submit_time = $1 WHERE id = $2",
      [submitTime, attempt.id]
    );
    await client.query(
      `INSERT INTO results (attempt_id, score, total, percentage, correct, wrong, skipped, status)
       VALUES ($1, $2, $3, $4, $5, $6, $7, $8)`,
      [
        attempt.id,
        result.score,
        result.total,
        result.percentage,
        result.correct,
        result.wrong,
        result.skipped,
        result.status
      ]
    );
    await client.query("COMMIT");
  } catch (err) {
    await client.query("ROLLBACK").catch(() => {});
    throw err;
  } finally {
    client.release();
  }

  const row = await findResultRow(db, attempt.id);
  if (!row) throw new AppError(500, "Could not load saved result.");
  return row;
}

async function buildResultJson(db, row) {
  const questions = await getAttemptQuestions(db, row.attempt_id);
  const savedMap = await getSavedAnswersMap(db, row.attempt_id);

  const subjectScores = [];
  const review = [];

  for (const q of questions) {
    const saved = savedMap[q.id];
    const chosen = saved ? saved.chosenOption : "";

    let sub = subjectScores.find((s) => s.subject === q.subject);
    if (!sub) {
      sub = { subject: q.subject, correct: 0, total: 0 };
      subjectScores.push(sub);
    }
    sub.total += 1;
    if (chosen && chosen === q.answer) sub.correct += 1;

    let outcome = "skipped";
    if (chosen) outcome = chosen === q.answer ? "correct" : "wrong";

    review.push({
      id: q.id,
      subject: q.subject,
      question: q.question,
      optionA: q.option_a,
      optionB: q.option_b,
      optionC: q.option_c,
      optionD: q.option_d,
      correctOption: q.answer,
      chosenOption: chosen,
      outcome
    });
  }

  const startTime = Number(row.start_time || 0);
  const submitTime = Number(row.submit_time || 0);
  let timeTakenSeconds = submitTime >= startTime ? submitTime - startTime : 0;
  if (timeTakenSeconds > EXAM_TIME_SECONDS) timeTakenSeconds = EXAM_TIME_SECONDS;

  return {
    resultId: row.result_id,
    attemptId: row.attempt_id,
    name: row.name,
    registerNo: row.register_no,
    score: row.score,
    total: row.total,
    percentage: Number(row.percentage),
    correct: row.correct,
    wrong: row.wrong,
    skipped: row.skipped,
    status: row.status,
    startTime,
    submitTime,
    timeTakenSeconds,
    subjects: subjectScores,
    review
  };
}

function formatListResultRow(row, rank) {
  const item = {
    resultId: row.result_id,
    attemptId: row.attempt_id,
    name: row.name,
    registerNo: row.register_no,
    score: row.score,
    total: row.total,
    percentage: Number(row.percentage),
    correct: row.correct,
    wrong: row.wrong,
    skipped: row.skipped,
    status: row.status,
    startTime: Number(row.start_time || 0),
    submitTime: Number(row.submit_time || 0)
  };
  if (rank !== undefined) item.rank = rank;
  return item;
}

function sortRankRows(rows) {
  return rows.slice().sort((a, b) => {
    const pctDiff = Number(b.percentage) - Number(a.percentage);
    if (pctDiff !== 0) return pctDiff;
    const scoreDiff = Number(b.score) - Number(a.score);
    if (scoreDiff !== 0) return scoreDiff;
    const timeA = Number(a.submit_time || 0) - Number(a.start_time || 0);
    const timeB = Number(b.submit_time || 0) - Number(b.start_time || 0);
    return timeA - timeB;
  });
}

module.exports = async function handler(req, res) {
  try {
    await ensureSchema();
    const db = getPool();

    const parsedUrl = new URL(req.url || "/", `https://${req.headers.host || "localhost"}`);
    const forwardedPath = parsedUrl.searchParams.get("__path");
    const pathname = (forwardedPath || parsedUrl.pathname).replace(/\/+$/, "") || "/";
    const method = (req.method || "GET").toUpperCase();

    // POST /api/register
    if (method === "POST" && pathname === "/api/register") {
      const body = await readJsonBody(req);
      const name = trim(body.name);
      const registerNo = toUpper(body.registerNo);
      const password = typeof body.password === "string" ? body.password : "";
      const confirmPassword = typeof body.confirmPassword === "string" ? body.confirmPassword : "";

      if (name.length < 2) {
        throw new AppError(400, "Please enter your full name (at least 2 characters).");
      }
      if (registerNo.length < 3 || registerNo.length > 30) {
        throw new AppError(400, "Register number must be between 3 and 30 characters.");
      }
      if (password.length < 6) {
        throw new AppError(400, "Password must be at least 6 characters long.");
      }
      if (password !== confirmPassword) {
        throw new AppError(400, "Password and confirm password do not match.");
      }

      const salt = randomHex(16);
      const hash = hashPassword(password, salt);

      try {
        await db.query(
          "INSERT INTO users (name, register_no, password_hash, salt, role) VALUES ($1, $2, $3, $4, 'student')",
          [name, registerNo, hash, salt]
        );
      } catch (err) {
        if (err && err.code === "23505") {
          throw new AppError(409, "This register number is already registered.");
        }
        throw err;
      }

      return sendJson(res, 201, {
        ok: true,
        message: "Registration successful! You can now log in."
      });
    }

    // POST /api/login
    if (method === "POST" && pathname === "/api/login") {
      const body = await readJsonBody(req);
      const registerNo = toUpper(body.registerNo);
      const password = typeof body.password === "string" ? body.password : "";

      if (!registerNo || !password) {
        throw new AppError(400, "Please enter both register number and password.");
      }

      const foundRes = await db.query(
        "SELECT id, name, register_no, password_hash, salt, role FROM users WHERE register_no = $1 LIMIT 1",
        [registerNo]
      );
      if (foundRes.rowCount === 0) {
        throw new AppError(401, "Invalid register number or password.");
      }

      const found = foundRes.rows[0];
      const expectedHash = hashPassword(password, found.salt);
      if (expectedHash !== found.password_hash) {
        throw new AppError(401, "Invalid register number or password.");
      }

      const token = randomHex(24);
      await db.query(
        "INSERT INTO sessions (token, user_id, created_at) VALUES ($1, $2, $3)",
        [token, found.id, nowSeconds()]
      );

      const homePage = homePageForRole(found.role);
      res.setHeader(
        "Set-Cookie",
        `exam_token=${token}; Path=/; HttpOnly; SameSite=Lax; Secure`
      );

      return sendJson(res, 200, {
        ok: true,
        message: "Login successful.",
        token,
        redirect: homePage,
        user: {
          id: found.id,
          name: found.name,
          registerNo: found.register_no,
          role: found.role,
          homePage
        }
      });
    }

    // POST /api/logout
    if (method === "POST" && pathname === "/api/logout") {
      const token = extractToken(req);
      if (token) {
        await db.query("DELETE FROM sessions WHERE token = $1", [token]);
      }
      res.setHeader(
        "Set-Cookie",
        "exam_token=; Path=/; Max-Age=0; HttpOnly; SameSite=Lax; Secure"
      );
      return sendJson(res, 200, { ok: true, message: "Logged out successfully." });
    }

    // GET /api/me
    if (method === "GET" && pathname === "/api/me") {
      const user = await requireAuth(req, db);
      return sendJson(res, 200, { ok: true, user });
    }

    // POST /api/exam/start
    if (method === "POST" && pathname === "/api/exam/start") {
      const user = await requireRole(req, db, "student");
      const now = nowSeconds();

      const openRes = await db.query(
        `SELECT id, user_id, start_time, submit_time, status
         FROM attempts
         WHERE user_id = $1 AND status = 'in_progress'
         ORDER BY id DESC
         LIMIT 1`,
        [user.id]
      );

      if (openRes.rowCount > 0) {
        const open = openRes.rows[0];
        const remaining = Number(open.start_time) + EXAM_TIME_SECONDS - now;
        if (remaining <= 0) {
          const row = await finalizeAttempt(db, open, user.id, now);
          return sendJson(res, 200, {
            ok: true,
            autoSubmitted: true,
            attemptId: row.attempt_id,
            message: "Your previous exam timer ended and was auto-submitted."
          });
        }

        const questions = await getAttemptQuestions(db, open.id);
        const savedAnswers = await getSavedAnswersMap(db, open.id);
        return sendJson(res, 200, {
          ok: true,
          resumed: true,
          attemptId: open.id,
          startTime: Number(open.start_time),
          timeLimitSeconds: EXAM_TIME_SECONDS,
          remainingSeconds: remaining,
          questions: questions.map(questionToJsonPublic),
          savedAnswers
        });
      }

      const allQRes = await db.query(
        "SELECT id, subject, question, option_a, option_b, option_c, option_d, answer FROM questions ORDER BY id ASC"
      );
      if (allQRes.rowCount < EXAM_QUESTION_COUNT) {
        throw new AppError(400, "Not enough questions. At least 10 are needed.");
      }
      const picked = shuffleArray(allQRes.rows).slice(0, EXAM_QUESTION_COUNT);

      const client = await db.connect();
      let attemptId;
      try {
        await client.query("BEGIN");
        const ins = await client.query(
          "INSERT INTO attempts (user_id, start_time, status) VALUES ($1, $2, 'in_progress') RETURNING id",
          [user.id, now]
        );
        attemptId = ins.rows[0].id;
        for (let i = 0; i < picked.length; i++) {
          await client.query(
            "INSERT INTO attempt_questions (attempt_id, question_id, position) VALUES ($1, $2, $3)",
            [attemptId, picked[i].id, i + 1]
          );
        }
        await client.query("COMMIT");
      } catch (err) {
        await client.query("ROLLBACK").catch(() => {});
        throw err;
      } finally {
        client.release();
      }

      return sendJson(res, 201, {
        ok: true,
        resumed: false,
        attemptId,
        startTime: now,
        timeLimitSeconds: EXAM_TIME_SECONDS,
        remainingSeconds: EXAM_TIME_SECONDS,
        questions: picked.map(questionToJsonPublic),
        savedAnswers: {}
      });
    }

    // POST /api/exam/save
    if (method === "POST" && pathname === "/api/exam/save") {
      const user = await requireRole(req, db, "student");
      const body = await readJsonBody(req);

      const attemptId = Number(body.attemptId);
      const questionId = Number(body.questionId);
      if (!Number.isInteger(attemptId) || !Number.isInteger(questionId)) {
        throw new AppError(400, "Attempt ID and Question ID are required.");
      }

      const chosen = toUpper(body.chosenOption);
      const marked = Boolean(body.marked);
      if (chosen && !isValidOption(chosen)) {
        throw new AppError(400, "Selected option must be A, B, C, or D.");
      }

      const attRes = await db.query(
        "SELECT id, user_id, start_time, status FROM attempts WHERE id = $1 LIMIT 1",
        [attemptId]
      );
      if (attRes.rowCount === 0) throw new AppError(404, "Exam attempt not found.");
      const attempt = attRes.rows[0];
      if (attempt.user_id !== user.id) {
        throw new AppError(403, "You cannot modify another student's exam.");
      }
      if (attempt.status !== "in_progress") {
        throw new AppError(409, "This exam has already been submitted.");
      }
      if (nowSeconds() >= Number(attempt.start_time) + EXAM_TIME_SECONDS) {
        throw new AppError(409, "Exam time is up.");
      }

      const qCheck = await db.query(
        "SELECT 1 FROM attempt_questions WHERE attempt_id = $1 AND question_id = $2 LIMIT 1",
        [attemptId, questionId]
      );
      if (qCheck.rowCount === 0) {
        throw new AppError(400, "Question is not part of this exam attempt.");
      }

      await db.query(
        `INSERT INTO responses (attempt_id, question_id, chosen_option, marked)
         VALUES ($1, $2, $3, $4)
         ON CONFLICT (attempt_id, question_id)
         DO UPDATE SET chosen_option = EXCLUDED.chosen_option, marked = EXCLUDED.marked`,
        [attemptId, questionId, chosen || null, marked]
      );

      return sendJson(res, 200, { ok: true, message: "Answer saved." });
    }

    // POST /api/exam/submit
    if (method === "POST" && pathname === "/api/exam/submit") {
      const user = await requireRole(req, db, "student");
      const body = await readJsonBody(req);
      const attemptId = Number(body.attemptId);
      if (!Number.isInteger(attemptId)) {
        throw new AppError(400, "Attempt ID is required.");
      }

      const attRes = await db.query(
        "SELECT id, user_id, start_time, submit_time, status FROM attempts WHERE id = $1 LIMIT 1",
        [attemptId]
      );
      if (attRes.rowCount === 0) throw new AppError(404, "Exam attempt not found.");
      const attempt = attRes.rows[0];
      if (attempt.user_id !== user.id) {
        throw new AppError(403, "You cannot submit another student's exam.");
      }
      if (attempt.status !== "in_progress") {
        throw new AppError(409, "This exam has already been submitted.");
      }

      const row = await finalizeAttempt(db, attempt, user.id, nowSeconds());
      const resultJson = await buildResultJson(db, row);
      return sendJson(res, 200, {
        ok: true,
        message: "Exam submitted successfully.",
        result: resultJson
      });
    }

    // GET /api/results/me
    if (method === "GET" && pathname === "/api/results/me") {
      const user = await requireRole(req, db, "student");
      const resRows = await db.query(
        `SELECT r.id AS result_id, r.attempt_id, a.user_id, u.name, u.register_no,
                r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status,
                a.start_time, a.submit_time
         FROM results r
         JOIN attempts a ON a.id = r.attempt_id
         JOIN users u ON u.id = a.user_id
         WHERE a.user_id = $1
         ORDER BY a.submit_time DESC, r.id DESC`,
        [user.id]
      );

      let bestScore = 0;
      let bestTotal = EXAM_QUESTION_COUNT;
      let bestPercentage = 0;
      const hasAttempts = resRows.rowCount > 0;

      for (const r of resRows.rows) {
        const pct = Number(r.percentage);
        if (pct > bestPercentage || (pct === bestPercentage && r.score > bestScore)) {
          bestPercentage = pct;
          bestScore = r.score;
          bestTotal = r.total;
        }
      }

      return sendJson(res, 200, {
        ok: true,
        results: resRows.rows.map((r) => formatListResultRow(r)),
        best: {
          hasAttempts,
          score: bestScore,
          total: bestTotal,
          percentage: bestPercentage
        }
      });
    }

    // GET /api/results/:attemptId
    const resultMatch = pathname.match(/^\/api\/results\/(\d+)$/);
    if (method === "GET" && resultMatch) {
      const user = await requireAuth(req, db);
      const attemptId = Number(resultMatch[1]);
      const row = await findResultRow(db, attemptId);
      if (!row) throw new AppError(404, "Result not found.");
      if (user.role !== "admin" && row.user_id !== user.id) {
        throw new AppError(403, "You do not have permission to view this result.");
      }
      const resultJson = await buildResultJson(db, row);
      return sendJson(res, 200, { ok: true, result: resultJson });
    }

    // GET /api/admin/questions
    if (method === "GET" && pathname === "/api/admin/questions") {
      await requireRole(req, db, "admin");
      const qRes = await db.query(
        "SELECT id, subject, question, option_a, option_b, option_c, option_d, answer FROM questions ORDER BY id ASC"
      );
      return sendJson(res, 200, {
        ok: true,
        questions: qRes.rows.map(questionToJsonAdmin)
      });
    }

    // POST /api/admin/questions
    if (method === "POST" && pathname === "/api/admin/questions") {
      await requireRole(req, db, "admin");
      const body = await readJsonBody(req);
      const q = validateQuestionInput(body);
      const ins = await db.query(
        `INSERT INTO questions (subject, question, option_a, option_b, option_c, option_d, answer)
         VALUES ($1, $2, $3, $4, $5, $6, $7)
         RETURNING id, subject, question, option_a, option_b, option_c, option_d, answer`,
        [q.subject, q.question, q.optionA, q.optionB, q.optionC, q.optionD, q.answer]
      );
      return sendJson(res, 201, {
        ok: true,
        message: "Question added successfully.",
        question: questionToJsonAdmin(ins.rows[0])
      });
    }

    // PUT /api/admin/questions/:id
    const questionIdMatch = pathname.match(/^\/api\/admin\/questions\/(\d+)$/);
    if (method === "PUT" && questionIdMatch) {
      await requireRole(req, db, "admin");
      const id = Number(questionIdMatch[1]);
      const body = await readJsonBody(req);
      const q = validateQuestionInput(body);
      const upd = await db.query(
        `UPDATE questions
         SET subject = $1, question = $2, option_a = $3, option_b = $4, option_c = $5, option_d = $6, answer = $7
         WHERE id = $8
         RETURNING id, subject, question, option_a, option_b, option_c, option_d, answer`,
        [q.subject, q.question, q.optionA, q.optionB, q.optionC, q.optionD, q.answer, id]
      );
      if (upd.rowCount === 0) throw new AppError(404, "Question not found.");
      return sendJson(res, 200, {
        ok: true,
        message: "Question updated successfully.",
        question: questionToJsonAdmin(upd.rows[0])
      });
    }

    // DELETE /api/admin/questions/:id
    if (method === "DELETE" && questionIdMatch) {
      await requireRole(req, db, "admin");
      const id = Number(questionIdMatch[1]);
      const del = await db.query("DELETE FROM questions WHERE id = $1", [id]);
      if (del.rowCount === 0) throw new AppError(404, "Question not found.");
      return sendJson(res, 200, {
        ok: true,
        message: "Question deleted successfully."
      });
    }

    // GET /api/admin/results
    if (method === "GET" && pathname === "/api/admin/results") {
      await requireRole(req, db, "admin");
      const search = trim(parsedUrl.searchParams.get("registerNo") || "");

      let rowsRes;
      if (search) {
        rowsRes = await db.query(
          `SELECT r.id AS result_id, r.attempt_id, a.user_id, u.name, u.register_no,
                  r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status,
                  a.start_time, a.submit_time
           FROM results r
           JOIN attempts a ON a.id = r.attempt_id
           JOIN users u ON u.id = a.user_id
           WHERE UPPER(u.register_no) LIKE UPPER($1)`,
          [`%${search}%`]
        );
      } else {
        rowsRes = await db.query(
          `SELECT r.id AS result_id, r.attempt_id, a.user_id, u.name, u.register_no,
                  r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status,
                  a.start_time, a.submit_time
           FROM results r
           JOIN attempts a ON a.id = r.attempt_id
           JOIN users u ON u.id = a.user_id`
        );
      }

      const sorted = sortRankRows(rowsRes.rows);
      const [studentsCount, passCount, failCount] = await Promise.all([
        db.query("SELECT COUNT(*)::int AS c FROM users WHERE role = 'student'"),
        db.query("SELECT COUNT(*)::int AS c FROM results WHERE status = 'PASS'"),
        db.query("SELECT COUNT(*)::int AS c FROM results WHERE status = 'FAIL'")
      ]);

      return sendJson(res, 200, {
        ok: true,
        results: sorted.map((r, i) => formatListResultRow(r, i + 1)),
        stats: {
          totalStudents: studentsCount.rows[0].c,
          passCount: passCount.rows[0].c,
          failCount: failCount.rows[0].c
        }
      });
    }

    // GET /api/admin/export
    if (method === "GET" && pathname === "/api/admin/export") {
      await requireRole(req, db, "admin");
      const rowsRes = await db.query(
        `SELECT r.id AS result_id, r.attempt_id, a.user_id, u.name, u.register_no,
                r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status,
                a.start_time, a.submit_time
         FROM results r
         JOIN attempts a ON a.id = r.attempt_id
         JOIN users u ON u.id = a.user_id`
      );
      const sorted = sortRankRows(rowsRes.rows);
      const lines = ["Rank,Name,Register No,Score,Total,Percentage,Correct,Wrong,Skipped,Status"];
      sorted.forEach((r, i) => {
        lines.push(
          [
            i + 1,
            csvEscape(r.name),
            csvEscape(r.register_no),
            r.score,
            r.total,
            r.percentage,
            r.correct,
            r.wrong,
            r.skipped,
            csvEscape(r.status)
          ].join(",")
        );
      });

      res.statusCode = 200;
      res.setHeader("Content-Type", "text/csv; charset=utf-8");
      res.setHeader("Content-Disposition", 'attachment; filename="exam_results.csv"');
      return res.end(lines.join("\n") + "\n");
    }

    return sendJson(res, 404, { ok: false, message: "API route not found." });
  } catch (err) {
    if (err instanceof AppError) {
      return sendJson(res, err.status, { ok: false, message: err.message });
    }
    console.error("[Vercel API error]", err);
    const code = err && err.code ? String(err.code) : "";
    const detail = code ? ` (error code: ${code})` : "";
    return sendJson(res, 500, {
      ok: false,
      message: "Something went wrong. Please try again." + detail
    });
  }
};
