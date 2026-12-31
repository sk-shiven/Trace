import { Analytics } from "@vercel/analytics/react";
import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import App from "./App";
import "./styles/app.css";
import "./styles/waitlist.css";

const analyticsProps = import.meta.env.PROD
  ? { scriptSrc: "/pulse/script.js", endpoint: "/pulse" }
  : {};

createRoot(document.getElementById("root")!).render(
  <StrictMode>
    <App />
    <Analytics {...analyticsProps} />
  </StrictMode>
);
