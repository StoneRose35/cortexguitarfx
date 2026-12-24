const T3K_CLIENT_ID = "t3k_pub_fTrPtWqwAiyUG7qIMfYgtwz5WbHYSMPq";
const T3K_REDIRECT_URL = "http://localhost:3000/t3kProcessor.php";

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

async function getUrlParams()
{
    const params = new URLSearchParams(window.location.search);
    const code = params.get('code');
    const state = params.get('state');
    const toneId = params.get('tone_id');
    const statePrevious = localStorage.getItem('t3k_state')

    if (code)
    {
        localStorage.setItem('t3k_code',code);
    }
    else
    {
        localStorage.removeItem('t3k_access_token');
        localStorage.removeItem('t3k_refresh_token');
        localStorage.removeItem('t3k_code');
    }
    if (state)
    {
        if (state !== statePrevious)
        {
            throw new Error("State mismatch, someone intercepted...");
        }
        localStorage.setItem('t3k_state',state);
    }
    else
    {
        localStorage.removeItem('t3k_state');
    }
    if(toneId)
    {
        localStorage.setItem('t3k_tone_id',toneId);
        // proceed with downloading the tone
        await exchangeToken();

        const tone = await authenticatedRequest(`https://www.tone3000.com/api/v1/tones/${toneId}`).then(r => r.json());

        // Fetch models, each has a model_url for downloading
        const {data: models } = await authenticatedRequest(`https://www.tone3000.com/api/v1/models?tone_id=${toneId}`).then(r => r.json());
        //console.log(models);
        //const dlResult=document.getElementById("downloadResult");
        //dlResult.innerHTML = "Downloaded " + models.length + " models";
        localStorage.setItem("t3k_tone",JSON.stringify(tone));
        localStorage.setItem('t3k_models',JSON.stringify(models.map(m => {
            return {"name": m.name,"url": m.model_url};
        })));
    }
    else
    {
        localStorage.removeItem('t3k_tone_id');
    }
}

getUrlParams();
