const T3K_CLIENT_ID = "t3k_pub_fTrPtWqwAiyUG7qIMfYgtwz5WbHYSMPq";
const T3K_REDIRECT_URL = "http://localhost:3000/t3kProcessor.php";
export async function goToTone3000()
{
    const codeVerifier = crypto.randomUUID().replace(/-/g, '') + crypto.randomUUID().replace(/-/g, '');
    const hash = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(codeVerifier));
    const codeChallenge = btoa(String.fromCharCode(...new Uint8Array(hash)))
    .replace(/\+/g, '-').replace(/\//g, '_').replace(/=/g, '');
    const state = crypto.randomUUID();

    localStorage.setItem('t3k_code_verifier', codeVerifier);
    localStorage.setItem('t3k_state', state);

    const params = new URLSearchParams({
    client_id: T3K_CLIENT_ID,
    redirect_uri: T3K_REDIRECT_URL,
    response_type: 'code',
    code_challenge: codeChallenge,
    code_challenge_method: 'S256',
    state,
    prompt: 'select_tone',
    // login_hint: 'user@example.com', // optional: pre-fill login form (OpenID / OAuth)
    // locale: 'zh-CN', // optional: Simplified Chinese UI. ui_locales is an OpenID alias.
    // prompt: 'select_tone' | 'load_tone'
    // architecture: '2',  // optional: 1 | 2 | 'custom'. Defaults to 2 (A2). Applies to select_tone and load_tone.
    // calibrated: 'true',  // optional: lock to tones with a calibrated model. Applies to select_tone and load_tone.
    // menubar: 'true',  // optional: show navigation bar with back/forward/refresh/close
    // preview: 'true',  // optional: audition players in the flow (demo-only playback). Applies to select_tone.
    });
    window.open(`https://www.tone3000.com/api/v1/oauth/authorize?${params}`, '_blank');
}
async function exchangeToken()
{
    const response = await fetch('https://www.tone3000.com/api/v1/oauth/token', {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({
        grant_type: 'authorization_code',
        code: localStorage.getItem('t3k_code'),
        code_verifier: localStorage.getItem('t3k_code_verifier'),
        redirect_uri: T3K_REDIRECT_URL,
        client_id: T3K_CLIENT_ID,
    }),
    });

    const { access_token, refresh_token, expires_in } = await response.json();
    localStorage.setItem('t3k_access_token',access_token);
    localStorage.setItem('t3k_refresh_token',refresh_token);
    localStorage.setItem('t3k_expires_at',String(Date.now() + expires_in * 1000));
}
async function refreshToken()
{
    const response = await fetch('https://www.tone3000.com/api/v1/oauth/token', {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({
        grant_type: 'refresh_token',
        refresh_token: localStorage.getItem('t3k_refresh_token'),
        client_id: T3K_CLIENT_ID,
    }),
    });

    const { access_token, refresh_token, expires_in } = await response.json();
    localStorage.setItem('t3k_access_token', access_token);
    localStorage.setItem('t3k_refresh_token', refresh_token);
    localStorage.setItem('t3k_expires_at', String(Date.now() + expires_in * 1000));
}
async function authenticatedRequest(url)
{
    const access_token = localStorage.getItem('t3k_access_token');
        
    const expiresAt = parseInt(localStorage.getItem('t3k_expires_at') || '0');
    if (Date.now() > expiresAt) await refreshToken();
    // Fetch tone metadata
    return fetch(url, {
    headers: { Authorization: `Bearer ${access_token}` },
    });
}

export async function downloadSelectedModel(selectedModel)
{
    const jsonModel = await authenticatedRequest(selectedModel).then(r => r.json());
    const utf8Encoder = new TextEncoder();
    fetch('nam2namb.php?shrink=0.1', {
        method: "POST", 
        body: utf8Encoder.encode(JSON.stringify(jsonModel))    
    }).then(binarycontent => 
        binarycontent.arrayBuffer()
    ).then(ab => {
        let bytearray = new Uint8Array(ab);
        document.getElementById("result").innerText = "downloaded " + bytearray.length + " bytes of binary nam";
        // from here on: load the bytearray via webusb into the ppfx
    });
}